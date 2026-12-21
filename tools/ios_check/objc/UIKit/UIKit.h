// Stand-ins for what ios/app/OrreiOS.m uses of Apple's SDK, as Apple declares it: to check its code on a PC
// (clang -fsyntax-only -I tools/ios_check/objc). Not for building anything.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
typedef signed char BOOL; typedef long NSInteger; typedef unsigned long NSUInteger; typedef double CGFloat; typedef double NSTimeInterval;
#define YES ((BOOL)1)
#define NO ((BOOL)0)
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define API_AVAILABLE(...)
#ifndef nil
#define nil ((id)0)
#endif
typedef struct { CGFloat x, y; } CGPoint; typedef struct { CGFloat width, height; } CGSize; typedef struct { CGPoint origin; CGSize size; } CGRect;
typedef struct { NSUInteger location, length; } NSRange;
static inline NSRange NSMakeRange(NSUInteger a, NSUInteger b) { return (NSRange){a, b}; }
static inline CGPoint CGPointMake(CGFloat x, CGFloat y) { return (CGPoint){x, y}; }
static inline CGRect CGRectMake(CGFloat x, CGFloat y, CGFloat w, CGFloat h) { return (CGRect){{x, y}, {w, h}}; }
CGFloat CGRectGetMidX(CGRect r); CGFloat CGRectGetMidY(CGRect r);
extern const CGPoint CGPointZero;
#pragma clang assume_nonnull begin
@class NSString, NSArray<T>, NSDictionary<K, V>, NSError, NSURL, NSMethodSignature, NSData, NSNotification;
@protocol NSObject
- (BOOL)isKindOfClass:(Class)c; - (BOOL)isEqual:(nullable id)o; - (BOOL)respondsToSelector:(SEL)s;
@property (readonly, copy) NSString* description;
@end
@protocol NSCopying @end
@interface NSObject <NSObject> + (instancetype)alloc; - (instancetype)init; + (instancetype)new; + (Class)class; - (id)copy; - (id)mutableCopy;
- (void)performSelector:(SEL)s withObject:(nullable id)o afterDelay:(NSTimeInterval)t; @end
@interface NSString : NSObject <NSCopying>
@property (readonly) NSUInteger length; @property (readonly, nullable) const char* UTF8String; @property (readonly) const char* fileSystemRepresentation;
@property (readonly, copy) NSString *lastPathComponent, *pathExtension, *lowercaseString, *stringByDeletingPathExtension;
+ (instancetype)stringWithFormat:(NSString*)f, ... __attribute__((format(__NSString__, 1, 2))); + (nullable instancetype)stringWithUTF8String:(const char*)s;
- (NSString*)stringByAppendingString:(NSString*)s; - (NSString*)stringByAppendingPathComponent:(NSString*)s; - (BOOL)isEqualToString:(NSString*)s;
- (NSString*)stringByReplacingOccurrencesOfString:(NSString*)a withString:(NSString*)b;
@end
@interface NSConstantString : NSString @end
@interface NSNumber : NSObject + (NSNumber*)numberWithInt:(int)v; + (NSNumber*)numberWithBool:(BOOL)v; + (NSNumber*)numberWithChar:(char)v; @property (readonly) BOOL boolValue; @end
@protocol NSFastEnumeration - (NSUInteger)countByEnumeratingWithState:(void*)s objects:(id _Nullable __unsafe_unretained[_Nonnull])b count:(NSUInteger)n; @end
@interface NSArray<__covariant T> : NSObject <NSFastEnumeration, NSCopying> @property (readonly) NSUInteger count; @property (readonly, nullable) T firstObject;
+ (instancetype)arrayWithObjects:(const T _Nonnull[_Nullable])o count:(NSUInteger)n; - (T)objectAtIndexedSubscript:(NSUInteger)i; - (BOOL)containsObject:(T)o; - (NSString*)componentsJoinedByString:(NSString*)s; @end
@interface NSMutableArray<T> : NSArray<T> + (instancetype)array; - (void)addObject:(T)o; @end
@interface NSDictionary<__covariant K, __covariant V> : NSObject <NSFastEnumeration, NSCopying> + (instancetype)dictionaryWithObjects:(const V _Nonnull[_Nullable])o forKeys:(const K <NSCopying> _Nonnull[_Nullable])k count:(NSUInteger)n; - (nullable V)objectForKeyedSubscript:(K)k; @end
@interface NSMutableDictionary<K, V> : NSDictionary<K, V> - (void)setObject:(nullable V)o forKeyedSubscript:(K <NSCopying>)k; @end
@interface NSData : NSObject + (nullable instancetype)dataWithContentsOfFile:(NSString*)path; @property (readonly) NSUInteger length; @property (readonly) const void* bytes; - (NSData*)subdataWithRange:(NSRange)r; @end
@interface NSMutableData : NSData + (instancetype)data; - (void)appendBytes:(const void*)b length:(NSUInteger)n; - (void)replaceBytesInRange:(NSRange)r withBytes:(nullable const void*)b length:(NSUInteger)n; @end
typedef NSString* NSURLResourceKey; extern NSURLResourceKey const NSURLIsExcludedFromBackupKey;
@interface NSURL : NSObject @property (readonly, nullable) NSString *host, *scheme, *lastPathComponent; + (nullable instancetype)URLWithString:(NSString*)s; + (NSURL*)fileURLWithPath:(NSString*)p; - (BOOL)setResourceValue:(nullable id)v forKey:(NSURLResourceKey)k error:(NSError* _Nullable* _Nullable)e; @end
@interface NSURLComponents : NSObject + (nullable instancetype)componentsWithURL:(NSURL*)u resolvingAgainstBaseURL:(BOOL)r; @property (nullable, copy) NSString* scheme; @property (readonly, nullable) NSURL* URL; @end
@interface NSURLRequest : NSObject + (instancetype)requestWithURL:(NSURL*)u; @property (readonly, nullable) NSURL* URL; @end
@interface NSError : NSObject @property (readonly) NSInteger code; @property (readonly, copy) NSString* localizedDescription; @end
enum { NSURLErrorCancelled = -999 };
@interface NSUUID : NSObject + (instancetype)UUID; @property (readonly) NSString* UUIDString; @end
@interface NSJSONSerialization : NSObject + (nullable NSData*)dataWithJSONObject:(id)o options:(NSUInteger)n error:(NSError* _Nullable* _Nullable)e; + (nullable id)JSONObjectWithData:(NSData*)d options:(NSUInteger)n error:(NSError* _Nullable* _Nullable)e; @end
@interface NSBundle : NSObject @property (class, readonly) NSBundle* mainBundle; @property (readonly, nullable) NSString *resourcePath, *privateFrameworksPath; - (nullable NSString*)pathForResource:(nullable NSString*)n ofType:(nullable NSString*)t; @end
@interface NSFileManager : NSObject @property (class, readonly) NSFileManager* defaultManager; - (BOOL)fileExistsAtPath:(NSString*)p; - (BOOL)removeItemAtURL:(NSURL*)u error:(NSError* _Nullable* _Nullable)e;
- (BOOL)moveItemAtURL:(NSURL*)a toURL:(NSURL*)b error:(NSError* _Nullable* _Nullable)e; - (BOOL)createDirectoryAtPath:(NSString*)p withIntermediateDirectories:(BOOL)y attributes:(nullable NSDictionary*)a error:(NSError* _Nullable* _Nullable)e; @end
typedef NSString* NSNotificationName;
@interface NSNotification : NSObject @property (readonly, nullable) id object; @end
@interface NSNotificationCenter : NSObject @property (class, readonly) NSNotificationCenter* defaultCenter; - (void)addObserver:(id)o selector:(SEL)s name:(nullable NSNotificationName)n object:(nullable id)x; - (void)postNotificationName:(NSNotificationName)n object:(nullable id)o; @end
enum { NSDocumentDirectory = 9, NSApplicationSupportDirectory = 14, NSUserDomainMask = 1 }; NSArray<NSString*>* NSSearchPathForDirectoriesInDomains(NSUInteger d, NSUInteger m, BOOL t);
void NSLog(NSString* f, ...) __attribute__((format(__NSString__, 1, 2))); NSString* NSStringFromClass(Class c);
/* UIKit */
typedef NSUInteger UIInterfaceOrientationMask; enum { UIInterfaceOrientationMaskPortrait = 2, UIInterfaceOrientationMaskLandscape = 24, UIInterfaceOrientationMaskAllButUpsideDown = 26, UIInterfaceOrientationMaskAll = 30 };
typedef struct { CGFloat top, left, bottom, right; } UIEdgeInsets; extern const UIEdgeInsets UIEdgeInsetsZero;
#define MAX(a, b) ((a) > (b) ? (a) : (b))
@interface NSThread : NSObject @property (class, readonly) BOOL isMainThread; @end
typedef NSUInteger UIViewAutoresizing; enum { UIViewAutoresizingFlexibleWidth = 2, UIViewAutoresizingFlexibleHeight = 16, UIViewAnimationOptionCurveEaseOut = 2 << 16 };
@interface UIColor : NSObject + (UIColor*)colorWithRed:(CGFloat)r green:(CGFloat)g blue:(CGFloat)b alpha:(CGFloat)a; @property (class, readonly) UIColor *whiteColor, *blackColor; @end
@interface UIFont : NSObject + (UIFont*)systemFontOfSize:(CGFloat)s; @end
@interface UIImage : NSObject + (nullable UIImage*)imageWithContentsOfFile:(NSString*)p; @end
@interface UIResponder : NSObject @end
@interface UIScene : UIResponder @end
@interface UIWindowSceneGeometryPreferences : NSObject @end
@interface UIWindowSceneGeometryPreferencesIOS : UIWindowSceneGeometryPreferences - (instancetype)initWithInterfaceOrientations:(UIInterfaceOrientationMask)m; @end
@interface UIWindowScene : UIScene - (void)requestGeometryUpdateWithPreferences:(UIWindowSceneGeometryPreferences*)p errorHandler:(nullable void (^)(NSError* error))h; @end
@interface NSSet<__covariant T> : NSObject <NSFastEnumeration> @property (readonly) NSUInteger count; @end
@interface UIView : UIResponder @property (readonly) UIEdgeInsets safeAreaInsets; @property CGRect frame, bounds; @property CGPoint center; @property CGFloat alpha; @property (getter=isHidden) BOOL hidden; @property (getter=isOpaque) BOOL opaque; @property BOOL userInteractionEnabled; @property (nullable, copy) UIColor* backgroundColor; @property UIViewAutoresizing autoresizingMask; @property NSInteger contentMode;
- (void)addSubview:(UIView*)v; - (void)insertSubview:(UIView*)v atIndex:(NSInteger)i; - (void)removeFromSuperview; + (void)animateWithDuration:(NSTimeInterval)t animations:(void (^)(void))a; + (void)animateWithDuration:(NSTimeInterval)t animations:(void (^)(void))a completion:(void (^ _Nullable)(BOOL finished))c; + (void)animateWithDuration:(NSTimeInterval)t delay:(NSTimeInterval)d options:(NSUInteger)o animations:(void (^)(void))a completion:(void (^ _Nullable)(BOOL finished))c; @end
enum { UIViewContentModeScaleAspectFit = 1, UIActivityIndicatorViewStyleMedium = 100, NSTextAlignmentCenter = 1 };
@interface UIImageView : UIView - (instancetype)initWithImage:(nullable UIImage*)i; @end
@interface UILabel : UIView @property (nullable, copy) NSString* text; @property UIColor* textColor; @property UIFont* font; @property NSInteger numberOfLines, textAlignment; @end
@interface UIActivityIndicatorView : UIView - (instancetype)initWithActivityIndicatorStyle:(NSInteger)s; @property UIColor* color; - (void)startAnimating; - (void)stopAnimating; @end
@interface UIScrollView : UIView @property BOOL bounces; @property (getter=isScrollEnabled) BOOL scrollEnabled; @property NSInteger contentInsetAdjustmentBehavior; - (void)setContentOffset:(CGPoint)p animated:(BOOL)a; @end
enum { UIScrollViewContentInsetAdjustmentNever = 2 };
@interface UIViewController : UIResponder - (void)setNeedsUpdateOfSupportedInterfaceOrientations; @property (null_resettable) UIView* view; - (void)viewDidLoad; - (void)viewDidLayoutSubviews; @property (nullable, readonly) UIViewController* presentedViewController; - (void)dismissViewControllerAnimated:(BOOL)a completion:(void (^ _Nullable)(void))c; - (void)presentViewController:(UIViewController*)v animated:(BOOL)a completion:(void (^ _Nullable)(void))c; @end
@interface UIScreen : NSObject @property (class, readonly) UIScreen* mainScreen; @property (readonly) CGFloat nativeScale; @property (readonly) CGRect bounds; @end
@interface UIWindow : UIView - (instancetype)initWithFrame:(CGRect)f; @property (nullable) UIViewController* rootViewController; @property CGFloat windowLevel; @property (readonly, getter=isKeyWindow) BOOL keyWindow; - (void)makeKeyAndVisible; - (void)makeKeyWindow; @end
extern const CGFloat UIWindowLevelNormal; extern NSString* const UITrackingRunLoopMode;
typedef const struct __CFString* CFStringRef; extern const CFStringRef kCFRunLoopDefaultMode; int CFRunLoopRunInMode(CFStringRef m, double s, unsigned char r); SEL NSSelectorFromString(NSString* s);
@interface UIApplication : UIResponder @property (readonly) NSSet<UIScene*>* connectedScenes; @property (class, readonly) UIApplication* sharedApplication; @property (readonly) NSArray<UIWindow*>* windows; @property (getter=isIdleTimerDisabled) BOOL idleTimerDisabled; - (void)openURL:(NSURL*)u options:(NSDictionary*)o completionHandler:(void (^ _Nullable)(BOOL ok))c; @end
@protocol UIApplicationDelegate <NSObject> @end
int UIApplicationMain(int c, char* _Nullable* _Nonnull v, NSString* _Nullable p, NSString* _Nullable d);
@interface UIPasteboard : NSObject @property (class, readonly) UIPasteboard* generalPasteboard; @property (nullable, copy) NSString* string; @end
enum { UIUserInterfaceIdiomPad = 1 };
@interface UIDevice : NSObject @property (readonly) NSInteger userInterfaceIdiom; @property (class, readonly) UIDevice* currentDevice; @property (getter=isBatteryMonitoringEnabled) BOOL batteryMonitoringEnabled; @property (readonly) float batteryLevel; @end
@interface NSProcessInfo : NSObject @property (class, readonly) NSProcessInfo* processInfo; @property (readonly) NSInteger thermalState; @end
enum { UIImpactFeedbackStyleLight, UIImpactFeedbackStyleMedium };
@interface UIFeedbackGenerator : NSObject - (void)prepare; @end
@interface UIImpactFeedbackGenerator : UIFeedbackGenerator - (instancetype)initWithStyle:(NSInteger)s; - (void)impactOccurred; - (void)impactOccurredWithIntensity:(CGFloat)i; @end
@interface UISelectionFeedbackGenerator : UIFeedbackGenerator - (void)selectionChanged; @end
enum { UIAlertControllerStyleAlert = 1, UIAlertActionStyleDefault = 0, UIAlertActionStyleCancel = 1 };
@interface UIAlertAction : NSObject + (instancetype)actionWithTitle:(nullable NSString*)t style:(NSInteger)s handler:(void (^ _Nullable)(UIAlertAction* a))h; @end
@interface UIAlertController : UIViewController + (instancetype)alertControllerWithTitle:(nullable NSString*)t message:(nullable NSString*)m preferredStyle:(NSInteger)s; - (void)addAction:(UIAlertAction*)a; @end
extern NSNotificationName const UIKeyboardDidHideNotification;
@class UIDocumentPickerViewController;
@protocol UIDocumentPickerDelegate <NSObject> @end
@class UTType;
@interface UIDocumentPickerViewController : UIViewController - (instancetype)initForOpeningContentTypes:(NSArray<UTType*>*)t asCopy:(BOOL)c; @property BOOL allowsMultipleSelection; @property (weak, nullable) id<UIDocumentPickerDelegate> delegate; @end
#pragma clang assume_nonnull end
/* libdispatch, Mach, POSIX */
typedef NSObject* dispatch_object_t; typedef NSObject* dispatch_queue_t; typedef NSObject* dispatch_source_t; typedef NSObject* dispatch_semaphore_t; typedef void (^dispatch_block_t)(void); typedef uint64_t dispatch_time_t;
#define DISPATCH_QUEUE_SERIAL NULL
#define DISPATCH_SOURCE_TYPE_READ ((const void*)0)
#define DISPATCH_TIME_NOW 0ull
#define NSEC_PER_SEC 1000000000ull
#define NSEC_PER_MSEC 1000000ull
#define QOS_CLASS_USER_INITIATED 25
dispatch_queue_t dispatch_get_main_queue(void); dispatch_queue_t dispatch_get_global_queue(long q, unsigned long f); dispatch_queue_t dispatch_queue_create(const char* l, void* a);
void dispatch_async(dispatch_queue_t q, dispatch_block_t b); void dispatch_after(dispatch_time_t t, dispatch_queue_t q, dispatch_block_t b); dispatch_time_t dispatch_time(dispatch_time_t w, int64_t d);
dispatch_semaphore_t dispatch_semaphore_create(long v); long dispatch_semaphore_signal(dispatch_semaphore_t s); long dispatch_semaphore_wait(dispatch_semaphore_t s, dispatch_time_t t);
dispatch_source_t dispatch_source_create(const void* t, uintptr_t h, unsigned long m, dispatch_queue_t q); void dispatch_source_set_event_handler(dispatch_source_t s, dispatch_block_t b); void dispatch_source_cancel(dispatch_source_t s); void dispatch_resume(dispatch_object_t o);
/* what the C stand-ins (make_headers.py) have no need of */
#ifndef MEMORY_OBJECT_NULL
#define MEMORY_OBJECT_NULL 0
#endif
#ifndef VM_PROT_NONE
#define VM_PROT_NONE 0
#define VM_PROT_ALL 7
#endif
char* dlerror(void);
int vm_map(unsigned task, unsigned long* at, unsigned long size, unsigned long mask, int flags, unsigned object, unsigned long offset, int copy, int prot, int max, unsigned inherit);
int socketpair(int domain, int type, int protocol, int* pair);
#ifndef AF_UNIX
#define AF_UNIX 1
#endif
#ifndef STDOUT_FILENO
#define STDOUT_FILENO 1
#define STDERR_FILENO 2
#endif
