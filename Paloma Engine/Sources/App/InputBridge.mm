//
//  InputBridge.mm
//  Paloma Engine
//
//  Objective-C++ bridge for input handling with ImGui support
//

#include "InputManager.hpp"
#include "imgui.h"
#include <Carbon/Carbon.h>
#import <Cocoa/Cocoa.h>

static bool g_mouseCaptured = false;

extern "C" void setMouseCaptured(bool captured) {
  g_mouseCaptured = captured;
  if (captured) {
    CGAssociateMouseAndMouseCursorPosition(false);
    [NSCursor hide];
  } else {
    CGAssociateMouseAndMouseCursorPosition(true);
    [NSCursor unhide];
  }
}

extern "C" bool isMouseCaptured() { return g_mouseCaptured; }

extern "C" void setupInputHandlers() {
  setMouseCaptured(true);

  // Keyboard events
  [NSEvent
      addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown
                                   handler:^NSEvent *(NSEvent *event) {
                                     ImGuiIO& io = ImGui::GetIO();
                                     if (event.characters.length > 0) {
                                         io.AddInputCharactersUTF8(event.characters.UTF8String);
                                     }
                                     if (event.keyCode == kVK_Escape) {
                                       setMouseCaptured(!g_mouseCaptured);
                                       return nil;
                                     }
                                     if (!g_mouseCaptured) return event;
                                     InputManager::shared().onKeyDown(event.keyCode);
                                     return nil;
                                   }];

  [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyUp
                                        handler:^NSEvent *(NSEvent *event) {
                                          if (!g_mouseCaptured) return event;
                                          InputManager::shared().onKeyUp(event.keyCode);
                                          return nil;
                                        }];

  // Mouse Move / Drag
  [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskMouseMoved | NSEventMaskLeftMouseDragged | NSEventMaskRightMouseDragged
                                        handler:^NSEvent *(NSEvent *event) {
                                          ImGuiIO& io = ImGui::GetIO();
                                          NSView* view = event.window.contentView;
                                          if (view) {
                                              NSPoint location = [view convertPoint:event.locationInWindow fromView:nil];
                                              io.AddMousePosEvent(location.x, view.bounds.size.height - location.y);
                                          }

                                          if (g_mouseCaptured) {
                                            InputManager::shared().onMouseMoved(event.deltaX, event.deltaY);
                                          }
                                          return event;
                                        }];

  // Mouse Buttons
  [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskLeftMouseDown | NSEventMaskLeftMouseUp | NSEventMaskRightMouseDown | NSEventMaskRightMouseUp
                                        handler:^NSEvent *(NSEvent *event) {
                                          ImGuiIO& io = ImGui::GetIO();
                                          
                                          int button = -1;
                                          bool down = false;
                                          if (event.type == NSEventTypeLeftMouseDown) { button = 0; down = true; }
                                          else if (event.type == NSEventTypeLeftMouseUp) { button = 0; down = false; }
                                          else if (event.type == NSEventTypeRightMouseDown) { button = 1; down = true; }
                                          else if (event.type == NSEventTypeRightMouseUp) { button = 1; down = false; }
                                          
                                          if (button != -1) io.AddMouseButtonEvent(button, down);
                                          
                                          if (!g_mouseCaptured && io.WantCaptureMouse) return nil;
                                          if (!g_mouseCaptured && event.type == NSEventTypeLeftMouseDown && !io.WantCaptureMouse) setMouseCaptured(true);
                                          return event;
                                        }];

  // Scroll Wheel
  [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskScrollWheel
                                        handler:^NSEvent *(NSEvent *event) {
                                          ImGuiIO& io = ImGui::GetIO();
                                          double wheel_x = event.scrollingDeltaX;
                                          double wheel_y = event.scrollingDeltaY;
                                          
                                          if (event.hasPreciseScrollingDeltas) {
                                              wheel_x *= 0.1; // Настройка чувствительности для тачпадов
                                              wheel_y *= 0.1;
                                          }
                                          
                                          if (wheel_x != 0 || wheel_y != 0) {
                                              io.AddMouseWheelEvent((float)wheel_x, (float)wheel_y);
                                          }
                                          
                                          if (!g_mouseCaptured && io.WantCaptureMouse) return nil;
                                          return event;
                                        }];
}
