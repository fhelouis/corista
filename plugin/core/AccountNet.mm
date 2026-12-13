// FCP CORISTA - trasporto HTTP della registrazione dell'email (NSURLSession), solo per i plugin sul Mac.
// Viene chiamato da un thread a parte (mai dal thread audio ne' dal thread principale): aspetta la risposta
// al massimo timeoutSec secondi. Nessuna classe Objective-C: niente conflitti fra AU e VST3 nella stessa DAW.
#import <Foundation/Foundation.h>

#include <string>

#include "Account.h"

static bool coristaHttpPost(const std::string& url, const std::string& body, double timeoutSec, std::string& reply) {
    @autoreleasepool {
        NSURL* u = [NSURL URLWithString:[NSString stringWithUTF8String:url.c_str()]];
        if (!u || !([u.scheme isEqualToString:@"https"] || [u.scheme isEqualToString:@"http"])) return false;
        NSMutableURLRequest* rq = [NSMutableURLRequest requestWithURL:u
                                                          cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                                      timeoutInterval:timeoutSec];
        rq.HTTPMethod = @"POST";
        [rq setValue:@"text/plain;charset=utf-8" forHTTPHeaderField:@"Content-Type"];
        rq.HTTPBody = [NSData dataWithBytes:body.data() length:body.size()];

        NSURLSessionConfiguration* cfg = [NSURLSessionConfiguration ephemeralSessionConfiguration];
        cfg.timeoutIntervalForRequest = timeoutSec;
        cfg.timeoutIntervalForResource = timeoutSec;
        NSURLSession* session = [NSURLSession sessionWithConfiguration:cfg];

        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block NSData* data = nil;
        __block bool ok = false;
        NSURLSessionDataTask* task = [session dataTaskWithRequest:rq
                                                completionHandler:^(NSData* d, NSURLResponse*, NSError* e) {
                                                    if (!e && d) { data = d; ok = true; }
                                                    dispatch_semaphore_signal(sem);
                                                }];
        [task resume];
        long timedOut = dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)((timeoutSec + 1) * NSEC_PER_SEC)));
        if (timedOut) {
            [task cancel];
            dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(2 * NSEC_PER_SEC)));
        }
        [session finishTasksAndInvalidate];
        if (timedOut || !ok || !data) return false;
        reply.assign((const char*)data.bytes, data.length);
        return true;
    }
}

// impostato al caricamento del bundle, prima di qualsiasi istanza del plugin
namespace {
struct InstallTransport {
    InstallTransport() { corista::account::setTransport(coristaHttpPost); }
};
InstallTransport gInstallTransport;
}  // namespace
