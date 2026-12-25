#import <AppKit/AppKit.h>
#include <assert.h>
#include <stdio.h>

@interface WineWindow : NSObject {
@public
    BOOL windowed;
}
- (BOOL)usesFreeWindowedCursor;
@end
@implementation WineWindow
- (BOOL)usesFreeWindowedCursor { return windowed; }
@end

@interface App : NSObject {
@public
    BOOL active;
    WineWindow *key;
}
- (BOOL)isActive;
- (NSWindow *)keyWindow;
@end
@implementation App
- (BOOL)isActive { return active; }
- (NSWindow *)keyWindow { return (NSWindow *)key; }
@end

static App *fixture;
#define NSApp fixture
static bool native_game_window_free_cursor = true;
@interface Cursor : NSObject {
    BOOL hasGameClipRequest;
    CGRect gameClipRequest;
@public
    CGRect applied;
}
@end
@implementation Cursor
- (BOOL)stopClippingCursor { applied = CGRectInfinite; return YES; }
- (BOOL)applyCursorClip:(CGRect)rect { applied = rect; return YES; }
#include "update.inc"
#include "request.inc"
@end

int main(void)
{
    fixture = [App new];
    fixture->active = YES;
    Cursor *cursor = [Cursor new];
    WineWindow *win = [WineWindow new];
    CGRect first = CGRectMake(50,60,30,40), latest = CGRectMake(100,120,45,65);
    assert([cursor requestCursorClip:first] && CGRectIsInfinite(cursor->applied));
    fixture->key = win;
    win->windowed = YES;
    assert([cursor updateGameCursorClipForWindow:(NSWindow *)win] && CGRectIsInfinite(cursor->applied));
    assert([cursor requestCursorClip:latest] && CGRectIsInfinite(cursor->applied));
    win->windowed = NO;
    assert([cursor updateGameCursorClipForWindow:(NSWindow *)win] && CGRectEqualToRect(cursor->applied, latest));
    assert([cursor updateGameCursorClipForWindow:nil] && CGRectIsInfinite(cursor->applied));
    assert([cursor updateGameCursorClipForWindow:(NSWindow *)win] && CGRectEqualToRect(cursor->applied, latest));
    win->windowed = YES;
    assert([cursor updateGameCursorClipForWindow:(NSWindow *)win] && CGRectIsInfinite(cursor->applied));
    assert([cursor requestCursorClip:CGRectInfinite]);
    win->windowed = NO;
    assert([cursor updateGameCursorClipForWindow:(NSWindow *)win] && CGRectIsInfinite(cursor->applied));
    puts("Cursor request transitions passed.");
}
