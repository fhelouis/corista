// FCP CORISTA - cartella del progetto della DAW (vedi ProjectDir.h): le parti del Mac.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include "ProjectDir.h"

#import <AppKit/AppKit.h>
#include <libproc.h>
#include <sys/proc_info.h>
#include <unistd.h>

#include <mutex>

namespace corista {
namespace project {

std::string hostBundleId() {
    NSString* b = [[NSBundle mainBundle] bundleIdentifier];
    return b.UTF8String ? b.UTF8String : "";
}
std::string hostVersion() {
    NSString* v = [[NSBundle mainBundle] objectForInfoDictionaryKey:@"CFBundleShortVersionString"];
    if (![v isKindOfClass:[NSString class]]) return {};
    std::string s = v.UTF8String ? v.UTF8String : "";
    return s.substr(0, s.find(' '));  // Live: "12.4.17 (2026-11-19_...)"
}

// titolo della finestra piu' grande dell'app (la finestra del progetto, non quella del plugin); letto sul thread principale
namespace {
std::mutex gTitleMx;
std::string gTitle;
bool gAsked = false;
void readTitle() {
    if (!NSApp) return;
    NSString* best = nil;
    CGFloat area = 0;
    for (NSWindow* w in [NSApp windows]) {
        if (!w.visible || w.title.length == 0) continue;
        const CGFloat a = w.frame.size.width * w.frame.size.height;
        if (a > area) { area = a; best = w.title; }
    }
    std::lock_guard<std::mutex> g(gTitleMx);
    gTitle = best.UTF8String ? best.UTF8String : "";
    gAsked = false;
}
}  // namespace
std::string hostWindowTitle() {
    if ([NSThread isMainThread]) readTitle();
    else {
        std::lock_guard<std::mutex> g(gTitleMx);
        if (!gAsked) { gAsked = true; dispatch_async(dispatch_get_main_queue(), ^{ readTitle(); }); }
    }
    std::lock_guard<std::mutex> g(gTitleMx);
    return gTitle;
}

std::vector<std::string> openFiles(int pid) {
    std::vector<std::string> v;
    if (pid <= 0) pid = getpid();
    const int n = proc_pidinfo(pid, PROC_PIDLISTFDS, 0, nullptr, 0);
    if (n <= 0) return v;
    std::vector<proc_fdinfo> fds(size_t(n) / sizeof(proc_fdinfo) + 16);
    const int got = proc_pidinfo(pid, PROC_PIDLISTFDS, 0, fds.data(), int(fds.size() * sizeof(proc_fdinfo)));
    if (got <= 0) return v;
    for (size_t i = 0; i < size_t(got) / sizeof(proc_fdinfo); ++i) {
        if (fds[i].proc_fdtype != PROX_FDTYPE_VNODE) continue;
        vnode_fdinfowithpath vi;
        if (proc_pidfdinfo(pid, fds[i].proc_fd, PROC_PIDFDVNODEPATHINFO, &vi, sizeof vi) == int(sizeof vi) && vi.pvip.vip_path[0])
            v.emplace_back(vi.pvip.vip_path);
    }
    return v;
}

int logicPid() {
    @autoreleasepool {
        NSArray<NSRunningApplication*>* a = [NSRunningApplication runningApplicationsWithBundleIdentifier:@"com.apple.logic10"];
        return a.count ? int(a.firstObject.processIdentifier) : 0;
    }
}

double logicLaunchTime() {
    @autoreleasepool {
        NSArray<NSRunningApplication*>* a = [NSRunningApplication runningApplicationsWithBundleIdentifier:@"com.apple.logic10"];
        return a.count && a.firstObject.launchDate ? a.firstObject.launchDate.timeIntervalSince1970 : 0;
    }
}
std::vector<std::string> logicDirs() {
    std::vector<std::string> v;
    @autoreleasepool {
        NSDictionary* d = [NSDictionary dictionaryWithContentsOfFile:[NSHomeDirectory() stringByAppendingPathComponent:@"Library/Preferences/com.apple.logic10.plist"]];
        for (int i = 1; i <= 9; ++i) {
            id x = d[[NSString stringWithFormat:@"DefaultDir%d", i]];
            if ([x isKindOfClass:[NSString class]] && [(NSString*)x length]) v.emplace_back([(NSString*)x stringByExpandingTildeInPath].UTF8String);
        }
    }
    return v;
}

bool revealInFinder(const std::string& path) {
    NSString* p = [NSString stringWithUTF8String:path.c_str()];
    if (!p) return false;
    dispatch_async(dispatch_get_main_queue(), ^{
        NSURL* u = [NSURL fileURLWithPath:p];
        [[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:@[ u ]];
    });
    return true;
}

}  // namespace project
}  // namespace corista
