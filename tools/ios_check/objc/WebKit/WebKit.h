#pragma once
#pragma clang assume_nonnull begin
@interface WKContentWorld : NSObject @property (class, readonly) WKContentWorld* pageWorld; @end
@interface WKScriptMessage : NSObject @property (readonly) id body; @end
@class WKUserContentController, WKWebView, WKNavigation, WKFrameInfo;
@protocol WKScriptMessageHandlerWithReply <NSObject> - (void)userContentController:(WKUserContentController*)c didReceiveScriptMessage:(WKScriptMessage*)m replyHandler:(void (^)(id _Nullable reply, NSString* _Nullable error))r; @end
@interface WKUserContentController : NSObject - (void)addScriptMessageHandlerWithReply:(id<WKScriptMessageHandlerWithReply>)h contentWorld:(WKContentWorld*)w name:(NSString*)n; - (void)removeAllScriptMessageHandlers; @end
enum { WKAudiovisualMediaTypeNone = 0 };
@interface WKWebViewConfiguration : NSObject @property NSUInteger mediaTypesRequiringUserActionForPlayback; @property BOOL allowsInlineMediaPlayback; @property WKUserContentController* userContentController; @end
typedef NSInteger WKNavigationActionPolicy; enum { WKNavigationActionPolicyCancel, WKNavigationActionPolicyAllow };
@interface WKNavigationAction : NSObject @property (readonly) NSURLRequest* request; @end
@interface NSURLResponse : NSObject @end
@interface NSHTTPURLResponse : NSURLResponse @property (readonly) NSInteger statusCode; @end
typedef NSInteger WKNavigationResponsePolicy; enum { WKNavigationResponsePolicyCancel, WKNavigationResponsePolicyAllow };
@interface WKNavigationResponse : NSObject @property (readonly) NSURLResponse* response; @end
@protocol WKNavigationDelegate <NSObject> @end
@protocol WKUIDelegate <NSObject> @end
@interface WKWebView : UIView - (instancetype)initWithFrame:(CGRect)f configuration:(WKWebViewConfiguration*)c; @property (readonly) WKWebViewConfiguration* configuration; @property (readonly) UIScrollView* scrollView; @property (weak, nullable) id<WKNavigationDelegate> navigationDelegate; @property (weak, nullable) id<WKUIDelegate> UIDelegate; @property BOOL allowsLinkPreview, inspectable; - (nullable WKNavigation*)loadRequest:(NSURLRequest*)r; - (void)stopLoading; @end
#pragma clang assume_nonnull end
