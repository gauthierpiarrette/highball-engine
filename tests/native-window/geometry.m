#import <AppKit/AppKit.h>
#import "macdrv_cocoa.h"
#include <assert.h>
#include <stdio.h>
#include <float.h>

#include "mask.inc"

@interface WineApplicationController : NSObject
+ (id)sharedController;
- (BOOL)clippingCursor;
@end
@implementation WineApplicationController
+ (id)sharedController { return nil; }
- (BOOL)clippingCursor { return NO; }
@end

static int lastEvent = -1;
static macdrv_event fixtureEvent;
#define macdrv_create_event(kind, win) (lastEvent = (kind), &fixtureEvent)
#define macdrv_release_event(event) ((void)0)
@interface EventQueue : NSObject
- (void)postEvent:(macdrv_event *)event;
@end

bool cursor_clipping_locks_windows = false, allow_immovable_windows = false;
@interface Geometry : NSObject {
@public
    EventQueue *queue;
    BOOL fullscreenButtonOnly, nativeGameWindow, enteringFullScreen, disabled, resizable, maximized;
    NSUInteger fixtureStyle;
    NSSize savedContentMinSize, savedContentMaxSize, currentMin, currentMax;
}
- (BOOL)preventResizing;
- (void)adjustFeaturesForState;
- (BOOL)windowShouldZoom:(NSWindow *)window toFrame:(NSRect)frame;
@end
@implementation Geometry
- (NSUInteger)styleMask { return fixtureStyle; }
- (BOOL)disabled { return disabled; }
- (NSWindowCollectionBehavior)collectionBehavior { return 0; }
- (NSButton *)standardWindowButton:(NSWindowButton)button { return nil; }
- (NSRect)wine_fractionalFrame { return NSMakeRect(0,0,640,480); }
- (NSRect)contentRectForFrameRect:(NSRect)frame { return frame; }
- (void)setContentMinSize:(NSSize)size { currentMin = size; }
- (void)setContentMaxSize:(NSSize)size { currentMax = size; }
- (void)setMovable:(BOOL)value {}
- (BOOL)allowsMovingWithMaximized:(BOOL)value { return YES; }
#include "fixed.inc"
#include "prevent.inc"
#include "limits.inc"
#include "zoom.inc"
@end

int main(void)
{
    Geometry *g = [Geometry new];
    struct macdrv_window_features wf = {0};
    wf.title_bar = TRUE;
    assert(!(style_mask_for_features(&wf) & NSWindowStyleMaskResizable));
    wf.native_game_window = TRUE;
    g->nativeGameWindow = YES;
    g->fixtureStyle = style_mask_for_features(&wf);
    assert(g->fixtureStyle & NSWindowStyleMaskResizable);
    g->savedContentMinSize = NSMakeSize(100,100);
    g->savedContentMaxSize = NSMakeSize(1600,1200);
    [g adjustFeaturesForState];
    assert(NSEqualSizes(g->currentMin, NSMakeSize(640,480)) && NSEqualSizes(g->currentMax, g->currentMin));
    g->enteringFullScreen = YES;
    [g adjustFeaturesForState];
    assert(g->currentMax.width == FLT_MAX && g->currentMax.height == FLT_MAX);
    g->enteringFullScreen = NO;
    g->fixtureStyle |= NSWindowStyleMaskFullScreen;
    [g adjustFeaturesForState];
    assert(NSEqualSizes(g->currentMin, NSZeroSize));
    g->fixtureStyle &= ~NSWindowStyleMaskFullScreen;
    [g adjustFeaturesForState];
    assert(NSEqualSizes(g->currentMax, NSMakeSize(640,480)) && NSEqualSizes(g->currentMin, g->currentMax));
    g->fullscreenButtonOnly = YES;
    assert(![g windowShouldZoom:nil toFrame:NSZeroRect] && lastEvent == -1);
    g->fullscreenButtonOnly = NO;
    assert(![g windowShouldZoom:nil toFrame:NSZeroRect] && lastEvent == WINDOW_MAXIMIZE_REQUESTED);
    g->resizable = YES;
    assert([g windowShouldZoom:nil toFrame:NSZeroRect]);
    [g adjustFeaturesForState];
    assert(NSEqualSizes(g->currentMin, g->savedContentMinSize) && NSEqualSizes(g->currentMax, g->savedContentMaxSize));
    puts("AppKit style and resize limits passed (headless).");
}
