#import <Foundation/Foundation.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

// Git and its transport helpers travel with the app, including after relocation.
bool gc_store_configure_git(void) {
  @autoreleasepool {
    NSBundle *bundle = NSBundle.mainBundle;
    NSString *helpers = [bundle.bundlePath stringByAppendingPathComponent:@"Contents/Helpers"];
    NSString *templates = [bundle.resourcePath stringByAppendingPathComponent:@"git-templates"];
    NSString *git = [helpers stringByAppendingPathComponent:@"git"];
    if (![NSFileManager.defaultManager isExecutableFileAtPath:git] || [helpers containsString:@":"])
      return false;
    NSString *search = NSProcessInfo.processInfo.environment[@"PATH"] ?: @"/usr/bin:/bin:/usr/sbin:/sbin";
    NSString *path = [NSString stringWithFormat:@"%@:%@:/opt/homebrew/bin:/usr/local/bin", helpers, search];
    return !setenv("PATH", path.fileSystemRepresentation, 1)
        && !setenv("GIT_EXEC_PATH", helpers.fileSystemRepresentation, 1)
        && !setenv("GIT_TEMPLATE_DIR", templates.fileSystemRepresentation, 1)
        && !setenv("GIT_TERMINAL_PROMPT", "0", 1);
  }
}

static NSString *const kGCBookmarksKey = @"GitClientRepositoryBookmarks";
static NSMutableDictionary<NSString *, NSURL *> *g_gc_access_urls;

static NSString *gc_path_key(const char *path) {
  if (!path || !path[0]) return nil;
  NSString *value = [NSString stringWithUTF8String:path];
  return value ? [NSURL fileURLWithPath:value].URLByStandardizingPath.path : nil;
}

static BOOL gc_path_is_container(NSString *path) {
  NSString *home = [NSURL fileURLWithPath:NSHomeDirectory()].URLByStandardizingPath.path;
  return [path isEqualToString:home] || [path hasPrefix:[home stringByAppendingString:@"/"]];
}

// Cache only resolved security-scoped URLs. Raw file URLs have no persistent grant.
static bool gc_access_start(NSString *path, NSData *bookmark, BOOL newly_selected) {
  BOOL stale = NO;
  NSURL *url = [NSURL URLByResolvingBookmarkData:bookmark
      options:NSURLBookmarkResolutionWithSecurityScope | NSURLBookmarkResolutionWithoutUI
      relativeToURL:nil bookmarkDataIsStale:&stale error:NULL];
  if (!url || ![url.path isEqualToString:path] || ![url startAccessingSecurityScopedResource]) return false;
  if (!g_gc_access_urls) g_gc_access_urls = [NSMutableDictionary dictionary];
  g_gc_access_urls[path] = url;
  if (newly_selected || stale) {
    if (stale) {
      NSData *fresh = [url bookmarkDataWithOptions:NSURLBookmarkCreationWithSecurityScope
                     includingResourceValuesForKeys:nil relativeToURL:nil error:NULL];
      if (fresh) bookmark = fresh;
    }
    NSUserDefaults *settings = NSUserDefaults.standardUserDefaults;
    NSMutableDictionary *saved = [[settings dictionaryForKey:kGCBookmarksKey] mutableCopy] ?: [NSMutableDictionary dictionary];
    saved[path] = bookmark;
    [settings setObject:saved forKey:kGCBookmarksKey];
  }
  return true;
}

bool gc_store_access_restore(const char *raw_path) {
  @autoreleasepool {
    NSString *path = gc_path_key(raw_path);
    if (!path) return false;
    if (g_gc_access_urls[path] || gc_path_is_container(path)) return true;
    NSData *bookmark = [NSUserDefaults.standardUserDefaults dictionaryForKey:kGCBookmarksKey][path];
    return [bookmark isKindOfClass:NSData.class] && gc_access_start(path, bookmark, NO);
  }
}

bool gc_store_access_ensure(const char *raw_path) {
  @autoreleasepool {
    if (gc_store_access_restore(raw_path)) return true;
    NSString *path = gc_path_key(raw_path);
    if (!path) return false;
    NSURL *url = [NSURL fileURLWithPath:path isDirectory:YES];
    NSData *bookmark = [url bookmarkDataWithOptions:NSURLBookmarkCreationWithSecurityScope
                       includingResourceValuesForKeys:nil relativeToURL:nil error:NULL];
    return bookmark && gc_access_start(path, bookmark, YES);
  }
}

void gc_store_access_prune(char (*paths)[512], int count) {
  @autoreleasepool {
    NSMutableSet *keep = [NSMutableSet set];
    for (int i = 0; paths && i < count; i++) {
      NSString *path = gc_path_key(paths[i]);
      if (path) [keep addObject:path];
    }
    NSUserDefaults *settings = NSUserDefaults.standardUserDefaults;
    NSMutableDictionary *saved = [[settings dictionaryForKey:kGCBookmarksKey] mutableCopy];
    NSUInteger previous = saved.count;
    for (NSString *path in saved.allKeys) if (![keep containsObject:path]) [saved removeObjectForKey:path];
    if (saved.count != previous) [settings setObject:saved forKey:kGCBookmarksKey];
    for (NSString *path in g_gc_access_urls.allKeys) {
      if ([keep containsObject:path]) continue;
      [g_gc_access_urls[path] stopAccessingSecurityScopedResource];
      [g_gc_access_urls removeObjectForKey:path];
    }
  }
}

void gc_store_access_shutdown(void) {
  @autoreleasepool {
    for (NSURL *url in g_gc_access_urls.allValues) [url stopAccessingSecurityScopedResource];
    [g_gc_access_urls removeAllObjects];
  }
}
