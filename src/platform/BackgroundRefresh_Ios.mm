// The system's background refresh on iOS (BGTaskScheduler, BGAppRefreshTask; DEV/PLAN-ios-background-fetch-and-
// receiving.md A). Only the system's side: the handler is registered in +load (Apple: every launch handler must be
// registered before application:didFinishLaunchingWithOptions: ends, and only once — a second registration of the same
// identifier kills the app); each task's begin and expiry go to the app's handlers; the app ends it with Finish. The
// identifier must be listed in Info.plist's BGTaskSchedulerPermittedIdentifiers (packaging/ios/Info.plist).
// Manual reference counting, as the rest of this folder.

#if defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE

#import <BackgroundTasks/BackgroundTasks.h>
#import <Foundation/Foundation.h>

#include "platform/BackgroundRefresh.h"

#include <cstdint>
#include <functional>
#include <mutex>
#include <utility>
#include "platform/types/Names.h"

@interface PpBackgroundRefreshBootstrap : NSObject
@end

namespace {

std::mutex g_mu;
bool g_registered = false;
std::function<void(uint64_t)> g_on_begin;
std::function<void(uint64_t)> g_on_expired;
BGTask* g_task = nil; // retained while running
uint64_t g_task_id = 0;
uint64_t g_next_task_id = 1;
/** g_task began while no handler was set: SetHandlers hands it over. */
bool g_begin_pending = false;

NSString* TaskIdentifier() {
  return [NSString stringWithUTF8String:pbr::BackgroundRefresh::kTaskIdentifier];
}

void HandleTask(BGTask* task) {
  BGTask* replaced = nil;
  uint64_t id = 0;
  std::function<void(uint64_t)> begin;
  {
    std::lock_guard lock(g_mu);
    replaced = g_task; // the system runs one at a time; an unfinished one is ended below
    g_task = [task retain];
    id = g_next_task_id++;
    g_task_id = id;
    begin = g_on_begin;
    g_begin_pending = !begin;
  }
  if (replaced != nil) {
    [replaced setTaskCompletedWithSuccess:NO];
    [replaced release];
  }
  task.expirationHandler = ^{
    std::function<void(uint64_t)> expired;
    {
      std::lock_guard lock(g_mu);
      expired = g_on_expired;
    }
    if (expired) {
      expired(id);
    } else {
      pp::dude::platform::BackgroundRefresh::Finish(id, false);
    }
  };
  if (begin) {
    begin(id);
  }
}

} // namespace

@implementation PpBackgroundRefreshBootstrap

+ (void)load {
  // Before UIApplicationMain, so before launch ends. A nil queue: the system's own serial background queue.
  @autoreleasepool {
    BOOL registered = NO;
    @try {
      registered = [[BGTaskScheduler sharedScheduler] registerForTaskWithIdentifier:TaskIdentifier()
                                                                         usingQueue:nil
                                                                      launchHandler:^(BGTask* task) {
                                                                        HandleTask(task);
                                                                      }];
    } @catch (NSException* exception) {
      NSLog(@"[bg-refresh] register threw: %@", exception.reason);
      registered = NO;
    }
    if (!registered) {
      NSLog(@"[bg-refresh] task handler not registered (identifier not in BGTaskSchedulerPermittedIdentifiers?)");
    }
    std::lock_guard lock(g_mu);
    g_registered = registered;
  }
}

@end

namespace pp::dude::platform {

bool BackgroundRefresh::Available() {
  std::lock_guard lock(g_mu);
  return g_registered;
}

void BackgroundRefresh::SetHandlers(std::function<void(uint64_t)> on_begin, std::function<void(uint64_t)> on_expired) {
  std::function<void(uint64_t)> deliver;
  uint64_t id = 0;
  {
    std::lock_guard lock(g_mu);
    g_on_begin = std::move(on_begin);
    g_on_expired = std::move(on_expired);
    if (g_begin_pending && g_task != nil && g_on_begin) {
      deliver = g_on_begin;
      id = g_task_id;
      g_begin_pending = false;
    }
  }
  if (deliver) {
    deliver(id);
  }
}

long BackgroundRefresh::Submit(const std::chrono::seconds earliest) {
  if (!Available()) {
    return -1; // no handler: a task the system launched would have nowhere to go
  }
  @autoreleasepool {
    BGAppRefreshTaskRequest* request =
        [[[BGAppRefreshTaskRequest alloc] initWithIdentifier:TaskIdentifier()] autorelease];
    request.earliestBeginDate = [NSDate dateWithTimeIntervalSinceNow:static_cast<NSTimeInterval>(earliest.count())];
    NSError* error = nil;
    if ([[BGTaskScheduler sharedScheduler] submitTaskRequest:request error:&error]) {
      return 0;
    }
    return error != nil ? static_cast<long>(error.code) : -2;
  }
}

void BackgroundRefresh::Finish(const uint64_t task, const bool success) {
  BGTask* done = nil;
  {
    std::lock_guard lock(g_mu);
    if (g_task == nil || g_task_id != task) {
      return; // already ended, or a newer task replaced it
    }
    done = g_task;
    g_task = nil;
    g_task_id = 0;
    g_begin_pending = false;
  }
  [done setTaskCompletedWithSuccess:success ? YES : NO];
  [done release];
}

} // namespace pp::dude::platform

#endif // TARGET_OS_IPHONE
#endif // __APPLE__
