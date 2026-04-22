//
//  ViewController.m
//  dlopenPOC
//

#import "../dyldplus/dlopen_utils.h"
#import "../dyldplus/misc_helpers.h"
#import "ViewController.h"
#import <mach-o/dyld.h>
#import <mach-o/dyld_images.h>

#import <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/wait.h>
#import <ifaddrs.h>

// xcrun -sdk iphonesimulator clang -fmodules  /Users/feet/code/dyldplus/testlib/testlib.m   -o /tmp/woot   -target arm64-apple-ios15.0-simulator -bundle
// cat /tmp/woot | nc 127.0.0.1 3501
#define LISTEN_PORT 3501
#define READ_CHUNK_SIZE 4096 /* 4 KiB blocks for syscalls */

void* read_all_bytes(int fd, size_t *out_size) {
    size_t       cap     = 0;             /* total bytes we have room for */
    size_t       len     = 0;             /* bytes actually filled        */
    char        *buffer  = NULL;          /* will hold the growing data   */
    
    char tmp[READ_CHUNK_SIZE];
    ssize_t n;
    
    while ((n = read(fd, tmp, sizeof(tmp))) > 0) {
        /* Grow the buffer if needed */
        if (len + (size_t)n > cap) {
            size_t new_cap = cap ? cap * 2 : READ_CHUNK_SIZE;   /* exponential growth */
            while (new_cap < len + (size_t)n)         /* catch huge reads   */
                new_cap *= 2;
            
            /* realloc() keeps existing data; calloc() only for the *first*
             allocation so the memory starts zero-filled. */
            char *new_buf = cap ?
            realloc(buffer, new_cap) :
            calloc(new_cap, 1);
            
            if (!new_buf) {            /* allocation failed */
                int saved_errno = errno;
                free(buffer);
                errno = saved_errno;
                return NULL;
            }
            buffer = new_buf;
            cap    = new_cap;
        }
        
        memcpy(buffer + len, tmp, (size_t)n);
        len += (size_t)n;
    }
    
    if (n < 0) {            /* read() reported an error */
        // TODO: clean up
//        int saved_errno = errno;
//        free(buffer);
//        errno = saved_errno;
//        return NULL;
    }
    
    /* Optionally shrink-to-fit or NUL-terminate for text data.
     Here we just report the exact size: */
    if (out_size) {
        *out_size = len;
    }
    
//    struct mach_header_64 *header = (void*)buffer;
//    header->filetype = MH_BUNDLE;
    
    
    return buffer;          /* caller must free() */
}

@interface DyldData : NSObject

// we probalby need a copy just in case bundles are used and removed from dyld
@property (nonatomic, strong) NSString *path;

@property (nonatomic, assign) struct mach_header_64* header;

@property (nonatomic, assign) uint32_t dylbIndex;

@end

@implementation DyldData
- (instancetype)initWithDylibIndex:(uint32_t)index {
    if (self = [super init]) {
        _path = [NSString stringWithCString:_dyld_get_image_name(index) encoding:NSUTF8StringEncoding];
        _header = (void*)_dyld_get_image_header(index);
        _dylbIndex = index;
    }
    return self;
}

- (NSString *)description {
    return [NSString stringWithFormat:@"%p %@", self.header, self.path ];
}

- (NSUInteger)hash {
    return (NSUInteger)_header;
}

//-(NSUInteger)hash {
//    return self.header.hash;
//}

- (BOOL)isEqual:(id)object {
    DyldData *other = object;
    if ([other isKindOfClass:[DyldData class]]) {
        return self.header == other.header;
    }
    return NO;
}

@end


@interface ViewController () <UITableViewDelegate, UITableViewDataSource>
@property (nonatomic, strong) UITableView *tableView;
@property (nonatomic, strong) NSMutableSet<DyldData *> *items;
@property (nonatomic, strong) NSMutableArray<DyldData *> *sortedData;
@property (nonatomic, strong) NSMutableArray<DyldData *> *specialDylibs;
@property (nonatomic, strong) UINavigationBar *navigationBar;
@property (nonatomic, assign) int socketFd;
- (void)refreshDataSourceAndCallTableViewReload:(BOOL)shouldReload;

@end

ViewController *g_viewController = nil;
static void image_update(unsigned imageCount, const struct mach_header* mhs[], const char* paths[]) {
    NSLog(@"bulk image update start! ***********************");
    for (int i = 0; i < imageCount; i++) {
        NSLog(@"%lx %s", (uintptr_t)mhs[i], paths[i]);
    }
    NSLog(@"bulk image update end ***************************");
    [g_viewController refreshDataSourceAndCallTableViewReload:YES];
}


@implementation ViewController


-(void)startServer {
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        int listenFD = -1;
        struct sockaddr_in addr; memset(&addr, 0, sizeof(addr));

        // 1) Open socket
        listenFD = socket(PF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (listenFD < 0) {
            NSLog(@"[Server] Unable to create socket (%d)", errno);
            return;
        }

        // 2) Allow address reuse
        int reuse = 1;
        if (setsockopt(listenFD, SOL_SOCKET, SO_REUSEADDR, &reuse, (socklen_t)sizeof(reuse)) != 0) {
            NSLog(@"[Server] SO_REUSEADDR failed (%d)", errno);
            close(listenFD);
            return;
        }

        // 3) Bind to INADDR_ANY:LISTEN_PORT
        addr.sin_family = AF_INET;
        addr.sin_port   = htons(LISTEN_PORT);
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        if (bind(listenFD, (struct sockaddr *)&addr, (socklen_t)sizeof(addr)) != 0) {
            NSLog(@"[Server] bind(%d) failed (%d)", LISTEN_PORT, errno);
            close(listenFD);
            return;
        }

        // 4) Start listening
        if (listen(listenFD, 8) != 0) {
            NSLog(@"[Server] listen failed (%d)", errno);
            close(listenFD);
            return;
        }

        NSLog(@"[Server] Listening on port %d", LISTEN_PORT);

        // 5) Accept loop
        for (;;) {
            struct sockaddr_in peer; memset(&peer, 0, sizeof(peer));
            socklen_t peerLen = (socklen_t)sizeof(peer);
            int connFD = accept(listenFD, (struct sockaddr *)&peer, &peerLen);
            if (connFD < 0) {
                if (errno == EINTR) { continue; }
                NSLog(@"[Server] accept failed (%d)", errno);
                break;
            }

            @autoreleasepool {
                // Log the remote endpoint
                char ipstr[INET_ADDRSTRLEN] = {0};
                inet_ntop(AF_INET, &peer.sin_addr, ipstr, sizeof(ipstr));
                uint16_t p = ntohs(peer.sin_port);
                NSLog(@"[Server] Connection from %s:%hu", ipstr, p);

                // Send a small greeting / network list
                const char* networkString = "ack. loading and checking dylib\n";
                send(connFD, networkString, strlen(networkString) + 1, 0);

                // Read payload and attempt to map+dlopen
                size_t total = 0;
                char *payload = read_all_bytes(connFD, &total);
                if (payload != NULL && total > 0) {
                    struct mach_header_64 *mh = (struct mach_header_64 *)payload;
                    void *mapped = NULL;
                    void *h = dlopen_mmap((void *)mh, &mapped);
                    if (h == NULL) {
                        NSLog(@"[Server] dlopen_mmap failed: %s", dlerror());
                    } else {
                        NSLog(@"[Server] dlopen_mmap succeeded (handle=%p)", h);
                    }
                    free(payload);
                } else {
                    NSLog(@"[Server] No bytes received or read failed");
                }
            }

            // Close connection
            if (connFD >= 0) {
                close(connFD);
            }
        }

        // Cleanup listen socket
        if (listenFD >= 0) {
            shutdown(listenFD, SHUT_RDWR);
            close(listenFD);
        }
        NSLog(@"[Server] Stopped");
    });
}


- (void)refreshDataSourceAndCallTableViewReload:(BOOL)shouldReload {
    
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_HIGH, 0), ^{
        if (self.items == nil) {
            self.items = [NSMutableSet set];
        }
        
        for (int i = 0; i < _dyld_image_count(); i++) {
            [self.items addObject:[[DyldData alloc] initWithDylibIndex:i]];
        }
        
        self.sortedData = [[[self.items allObjects] sortedArrayUsingComparator:^NSComparisonResult(DyldData* obj1, DyldData* obj2) {
            
            return obj1.dylbIndex > obj2.dylbIndex;
        }] mutableCopy];
        
        self.specialDylibs = [[self.sortedData filteredArrayUsingPredicate:[NSPredicate predicateWithBlock:^BOOL(id  _Nullable evaluatedObject, NSDictionary<NSString *,id> * _Nullable bindings) {
            
            DyldData *data = evaluatedObject;
            return [data.path containsString:@"[MEMORY]"];
        }]] mutableCopy];
        
        if (shouldReload) {
            dispatch_async(dispatch_get_main_queue(), ^{
                [self.tableView reloadData];
            });
        }
    });
}


- (void)setupNavigationBar {
    self.navigationBar = [[UINavigationBar alloc] init];
    self.navigationBar.translatesAutoresizingMaskIntoConstraints = NO;

    UINavigationItem *navItem = [[UINavigationItem alloc] initWithTitle:@"hello"];
//                                                                                  target:self
//                                                                                  action:@selector(addButtonTapped)];
//    navItem.rightBarButtonItem = rightButton;
    self.navigationBar.items = @[navItem];
//
//    [self.view addSubview:self.navigationBar];
//
//    // Auto Layout constraints
//    UILayoutGuide *safeArea = self.view.safeAreaLayoutGuide;
//    [NSLayoutConstraint activateConstraints:@[
//        [self.navigationBar.topAnchor constraintEqualToAnchor:safeArea.topAnchor],
//        [self.navigationBar.leadingAnchor constraintEqualToAnchor:safeArea.leadingAnchor],
//        [self.navigationBar.trailingAnchor constraintEqualToAnchor:safeArea.trailingAnchor],
//        [self.navigationBar.heightAnchor constraintEqualToConstant:44.0]
//    ]];
}


- (void)viewDidLoad {
    [super viewDidLoad];
    g_viewController = self;
    
    [self setupNavigationBar];
    
    [self startServer];

    // private API
    extern void _dyld_register_for_bulk_image_loads(void (*func)(unsigned imageCount, const struct mach_header* mhs[], const char* paths[]));
    _dyld_register_for_bulk_image_loads(image_update);
    
    // 3) Create and configure the UITableView
    self.tableView = [[UITableView alloc] initWithFrame:CGRectZero style:UITableViewStyleInsetGrouped];
    self.tableView.translatesAutoresizingMaskIntoConstraints = NO;
    
    // Register a basic UITableViewCell for reuse
    [self.tableView registerClass:[UITableViewCell class]
           forCellReuseIdentifier:@"cell"];
    
    // Assign dataSource and delegate
    self.tableView.dataSource = self;
    self.tableView.delegate   = self;
    
    // 4) Add it to the view hierarchy
    [self.view addSubview:self.tableView];
    
    // 5) Pin the tableView to the safe area with Auto Layout
    UILayoutGuide *safeArea = self.view.safeAreaLayoutGuide;
    [NSLayoutConstraint activateConstraints:@[
        [self.tableView.topAnchor constraintEqualToAnchor:safeArea.topAnchor],
        [self.tableView.leadingAnchor constraintEqualToAnchor:safeArea.leadingAnchor],
        [self.tableView.trailingAnchor constraintEqualToAnchor:safeArea.trailingAnchor],
        [self.tableView.bottomAnchor constraintEqualToAnchor:safeArea.bottomAnchor]
    ]];
    
    [self refreshDataSourceAndCallTableViewReload:YES];
    
  void* h =    dlopen("/Library/Developer/CoreSimulator/Volumes/iOS_23C54/Library/Developer/CoreSimulator/Profiles/Runtimes/iOS 26.2.simruntime/Contents/Resources/RuntimeRoot/System/Library/Frameworks/Accelerate.framework/Frameworks/vImage.framework/Libraries/libCGInterfaces.dylib", 2);
    dlopen_dump_handle(h);
}


#pragma mark - UITableViewDataSource
- (NSInteger)numberOfSectionsInTableView:(UITableView *)tableView {
    return 2;
}

- (NSInteger)tableView:(UITableView *)tableView numberOfRowsInSection:(NSInteger)section {
    if (section == 0) {
        return self.specialDylibs.count;
    }
    return self.sortedData.count;
}

- (NSString *)tableView:(UITableView *)tableView titleForHeaderInSection:(NSInteger)section {
    if (section == 0) {
        return @"Memory Dylibs";
    }
    
    return @"Dylibs";
}

- (UITableViewCell *)tableView:(UITableView *)tableView
         cellForRowAtIndexPath:(NSIndexPath *)indexPath
{
    UITableViewCell *cell =
        [tableView dequeueReusableCellWithIdentifier:@"cell"
                                        forIndexPath:indexPath];
    
    // Configure the cell’s text label
    DyldData *data = indexPath.section == 0 ? self.specialDylibs[indexPath.row] : self.sortedData[indexPath.row];
    cell.textLabel.text = [NSString stringWithFormat:@"%4d %p %@", data.dylbIndex, data.header, data.path.lastPathComponent];
    cell.textLabel.lineBreakMode = NSLineBreakByTruncatingHead;
    return cell;
}


- (void)tableView:(UITableView *)tableView commitEditingStyle:(UITableViewCellEditingStyle)editingStyle
                                      forRowAtIndexPath:(NSIndexPath *)indexPath {
    if (editingStyle == UITableViewCellEditingStyleDelete) {
        // Remove the item from the data source
        DyldData *data = indexPath.section == 0 ? self.specialDylibs[indexPath.row] : self.sortedData[indexPath.row];
        void *handle = dlopen(data.path.UTF8String, RTLD_NOLOAD);
        NSLog(@"attempting to dlclose hande: %p (%p) %s", handle, data.header, data.path.UTF8String);
        // 2 dlcloses since we need to decrement the dlopen we just made
        dlclose(handle);
        NSLog(@"dlclose: %d", dlclose(handle));
        
        if (indexPath.section == 0) {
            [self.specialDylibs removeObjectAtIndex:indexPath.row];
        } else {
            [self.sortedData removeObjectAtIndex:indexPath.row];
        }
//        [self refreshDataSourceAndCallTableViewReload:(BOOL)shouldReload];
//        [self.tableView reloadData];
        
        // Delete the row from the table view with animation
        [tableView deleteRowsAtIndexPaths:@[indexPath] withRowAnimation:UITableViewRowAnimationAutomatic];
    }
}

#pragma mark - UITableViewDelegate

// (Optional) If you want to handle row selection, implement didSelectRowAtIndexPath:
- (void)tableView:(UITableView *)tableView didSelectRowAtIndexPath:(NSIndexPath *)indexPath {
    // Example: simply deselect with animation
    [tableView deselectRowAtIndexPath:indexPath animated:YES];
    // You could push a detail view controller or perform any action here.
}


@end

