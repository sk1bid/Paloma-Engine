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
#import <AppKit/NSHapticFeedback.h>

static bool g_mouseCaptured = false;

// Маппинг клавиш macOS (Virtual Key Codes) в ImGuiKey
static ImGuiKey mapMacOSKeyToImGuiKey(unsigned short keyCode) {
    switch (keyCode) {
        case 51: return ImGuiKey_Backspace;
        case 36: return ImGuiKey_Enter;
        case 48: return ImGuiKey_Tab;
        case 53: return ImGuiKey_Escape;
        case 49: return ImGuiKey_Space;
        case 117: return ImGuiKey_Delete;
        case 123: return ImGuiKey_LeftArrow;
        case 124: return ImGuiKey_RightArrow;
        case 125: return ImGuiKey_DownArrow;
        case 126: return ImGuiKey_UpArrow;
        case 115: return ImGuiKey_Home;
        case 119: return ImGuiKey_End;
        case 116: return ImGuiKey_PageUp;
        case 121: return ImGuiKey_PageDown;
        case 55: return ImGuiKey_LeftSuper; // Command
        case 56: return ImGuiKey_LeftShift;
        case 58: return ImGuiKey_LeftAlt;
        case 59: return ImGuiKey_LeftCtrl;
        default: return ImGuiKey_None;
    }
}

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
  // Мышь изначально НЕ захвачена, игра сама решит, когда её захватить (например, в OnEnter)
  setMouseCaptured(false);

  // Keyboard events
  [NSEvent
      addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown
                                   handler:^NSEvent *(NSEvent *event) {
                                     ImGuiIO& io = ImGui::GetIO();
                                     if (event.characters.length > 0) {
                                         io.AddInputCharactersUTF8(event.characters.UTF8String);
                                     }
                                     
                                     // Маппинг и передача клавиш в ImGui
                                     ImGuiKey imguiKey = mapMacOSKeyToImGuiKey(event.keyCode);
                                     if (imguiKey != ImGuiKey_None) {
                                         io.AddKeyEvent(imguiKey, true);
                                     }
                                     
                                     // Всегда передаем нажатия в InputManager, чтобы игра могла их видеть
                                     InputManager::shared().onKeyDown(event.keyCode);

                                     // Если мышь захвачена ИЛИ ImGui печатает текст — поглощаем событие, чтобы macOS не пищала
                                     if (g_mouseCaptured || io.WantCaptureKeyboard) return nil;
                                     return event;
                                   }];

  [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyUp
                                        handler:^NSEvent *(NSEvent *event) {
                                          ImGuiIO& io = ImGui::GetIO();
                                          ImGuiKey imguiKey = mapMacOSKeyToImGuiKey(event.keyCode);
                                          if (imguiKey != ImGuiKey_None) {
                                              io.AddKeyEvent(imguiKey, false);
                                          }

                                          InputManager::shared().onKeyUp(event.keyCode);
                                          if (g_mouseCaptured) return nil;
                                          return event;
                                        }];

  // Mouse Move / Drag
  [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskMouseMoved | NSEventMaskLeftMouseDragged | NSEventMaskRightMouseDragged
                                        handler:^NSEvent *(NSEvent *event) {
                                          ImGuiIO& io = ImGui::GetIO();
                                          NSView* view = event.window.contentView;
                                          if (view) {
                                              NSPoint location = [view convertPoint:event.locationInWindow fromView:nil];
                                              float flippedY = view.bounds.size.height - location.y;
                                              io.AddMousePosEvent(location.x, flippedY);
                                              InputManager::shared().onMousePositionChanged(location.x, flippedY);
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
                                          
                                          if (button != -1) {
                                              io.AddMouseButtonEvent(button, down);
                                              if (down) {
                                                  InputManager::shared().onMouseDown(button);
                                              } else {
                                                  InputManager::shared().onMouseUp(button);
                                              }
                                          }
                                          
                                          if (!g_mouseCaptured && io.WantCaptureMouse) return nil;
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

extern "C" void triggerHapticFeedback() {
    if (@available(macOS 10.11, *)) {
        [[NSHapticFeedbackManager defaultPerformer] performFeedbackPattern:NSHapticFeedbackPatternGeneric performanceTime:NSHapticFeedbackPerformanceTimeNow];
    }
}
