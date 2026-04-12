//
//  testlib.m
//  testlib
//

#import "testlib.h"

static bool objcloadcheck = false ;
static bool constructorInitCheck = false ;


@interface MEOWMEOWWOW : NSObject
@end
@implementation MEOWMEOWWOW
+ (void)load {
    NSLog(@"%s: %d objc constructor success!", __FUNCTION__, __LINE__);
    // force the +initialize call
    __unused MEOWMEOWWOW *yo = [[MEOWMEOWWOW alloc] init];
}

+ (void)initialize {
    NSLog(@"%s: %d constructor success!", __FUNCTION__, __LINE__);
}
@end

@implementation NSObject (YAYAYAYYAYAYA)
+ (void)load {
    NSLog(@"%s: %d objc protocol constructor success!", __FUNCTION__, __LINE__);
}
@end

__attribute__((constructor)) void oninit(void) {
    NSLog(@"%s: %d constructor success!", __FUNCTION__, __LINE__);
    atexit_b(^{
        NSLog(@"%s: %d atexit destructor success!", __FUNCTION__, __LINE__);
    });
}

__attribute__((destructor)) void goodbye(void) {
    NSLog(@"%s: %d destructor success!", __FUNCTION__, __LINE__);
}

void omgitsworking(void) {
    extern int __dso_handle;
    NSLog(@"%s: %d woot it's working from NSLog %p", __FUNCTION__, __LINE__, &__dso_handle);
    printf("%s: %d woot from printf\n", __FUNCTION__, __LINE__);
}

int main(int argc, const char * argv[]) {
    printf("calling in from main\n");
    return 0;
}
