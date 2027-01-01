//go:build windows

// SPDX-License-Identifier: GPL-3.0-only
package main

import (
	"context"
	"encoding/json"
	"errors"
	"os"
	"runtime"
	"sync/atomic"
	"syscall"
	"time"
	"unsafe"

	"github.com/liteldev/LeviLauncher/internal/nativeinstall"
	"golang.org/x/sys/windows"
)

var (
	signInUser32   = windows.NewLazySystemDLL("user32.dll")
	signInKernel32 = windows.NewLazySystemDLL("kernel32.dll")

	signInRegisterClassExW  = signInUser32.NewProc("RegisterClassExW")
	signInCreateWindowExW   = signInUser32.NewProc("CreateWindowExW")
	signInDefWindowProcW    = signInUser32.NewProc("DefWindowProcW")
	signInDestroyWindow     = signInUser32.NewProc("DestroyWindow")
	signInShowWindow        = signInUser32.NewProc("ShowWindow")
	signInUpdateWindow      = signInUser32.NewProc("UpdateWindow")
	signInSetLayeredAttrs   = signInUser32.NewProc("SetLayeredWindowAttributes")
	signInPeekMessageW      = signInUser32.NewProc("PeekMessageW")
	signInTranslateMessage  = signInUser32.NewProc("TranslateMessage")
	signInDispatchMessageW  = signInUser32.NewProc("DispatchMessageW")
	signInPostQuitMessage   = signInUser32.NewProc("PostQuitMessage")
	signInSetForeground     = signInUser32.NewProc("SetForegroundWindow")
	signInGetSystemMetrics  = signInUser32.NewProc("GetSystemMetrics")
	signInGetModuleHandleW  = signInKernel32.NewProc("GetModuleHandleW")
	signInWindowClosed      atomic.Bool
	signInWindowProcAddress = syscall.NewCallback(signInWndProc)
)

type signInWndClassEx struct {
	cbSize        uint32
	style         uint32
	lpfnWndProc   uintptr
	cbClsExtra    int32
	cbWndExtra    int32
	hInstance     uintptr
	hIcon         uintptr
	hCursor       uintptr
	hbrBackground uintptr
	lpszMenuName  *uint16
	lpszClassName *uint16
	hIconSm       uintptr
}

type signInMsg struct {
	hwnd     uintptr
	message  uint32
	wParam   uintptr
	lParam   uintptr
	time     uint32
	pt       struct{ X, Y int32 }
	lPrivate uint32
}

func signInWndProc(hwnd, msg, wParam, lParam uintptr) uintptr {
	switch msg {
	case 0x0010: // WM_CLOSE
		signInWindowClosed.Store(true)
		_, _, _ = signInDestroyWindow.Call(hwnd)
		return 0
	case 0x0002: // WM_DESTROY
		_, _, _ = signInPostQuitMessage.Call(0)
		return 0
	}
	value, _, _ := signInDefWindowProcW.Call(hwnd, msg, wParam, lParam)
	return value
}

func createSignInWindow() (uintptr, error) {
	className, _ := windows.UTF16PtrFromString("AclBedrockSignInWindow")
	instance, _, _ := signInGetModuleHandleW.Call(0)
	class := signInWndClassEx{
		cbSize:        uint32(unsafe.Sizeof(signInWndClassEx{})),
		lpfnWndProc:   signInWindowProcAddress,
		hInstance:     instance,
		hbrBackground: 16,
		lpszClassName: className,
	}
	atom, _, registerErr := signInRegisterClassExW.Call(uintptr(unsafe.Pointer(&class)))
	if atom == 0 && registerErr != windows.ERROR_CLASS_ALREADY_EXISTS {
		return 0, registerErr
	}
	// The Windows AccountsSettingsPane flyout still needs a real top-level
	// owner window on this UI thread, but it must not show a legacy custom
	// window or hint text.  A 1x1 fully transparent popup tool window keeps the
	// system account panel anchored and active while staying invisible.
	const (
		wsPopup            = 0x80000000
		wsExToolWindow     = 0x00000080
		wsExLayered        = 0x00080000
		swShow             = 5
		lwaAlpha           = 0x00000002
	)
	title, _ := windows.UTF16PtrFromString("")
	screenWidth, _, _ := signInGetSystemMetrics.Call(0)
	x := int(screenWidth) - 16
	if x < 0 {
		x = 0
	}
	const y = 8
	hwnd, _, createErr := signInCreateWindowExW.Call(
		wsExToolWindow|wsExLayered,
		uintptr(unsafe.Pointer(className)),
		uintptr(unsafe.Pointer(title)),
		wsPopup,
		uintptr(x),
		uintptr(y),
		1,
		1,
		0,
		0,
		instance,
		0,
	)
	if hwnd == 0 {
		return 0, createErr
	}
	_, _, _ = signInSetLayeredAttrs.Call(hwnd, 0, 0, lwaAlpha)
	_, _, _ = signInShowWindow.Call(hwnd, swShow)
	_, _, _ = signInUpdateWindow.Call(hwnd)
	_, _, _ = signInSetForeground.Call(hwnd)
	return hwnd, nil
}

type signInDispatch struct {
	fn   func()
	done chan struct{}
}

func runSignIn(cacheDir string) int {
	runtime.LockOSThread()
	signInWindowClosed.Store(false)
	hwnd, err := createSignInWindow()
	if err != nil {
		_ = json.NewEncoder(os.Stdout).Encode(map[string]any{"error": "ERR_AUTH_UI_UNAVAILABLE", "detail": err.Error()})
		return 1
	}
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	tasks := make(chan signInDispatch)
	dispatch := func(fn func()) {
		completed := make(chan struct{})
		delivered := false
		for !delivered {
			select {
			case tasks <- signInDispatch{fn: fn, done: completed}:
				delivered = true
			case <-ctx.Done():
				return
			}
		}
		select {
		case <-completed:
		case <-ctx.Done():
		}
	}
	done := make(chan error, 1)
	go func() {
		done <- nativeinstall.SignInSharedAccount(ctx, cacheDir, hwnd, dispatch)
	}()
	var message signInMsg
	closed := false
	finished := false
	var signInErr error
	for !finished {
		// Run callbacks synchronously on the window owner thread.
		for {
			select {
			case task := <-tasks:
				task.fn()
				close(task.done)
				continue
			default:
			}
			break
		}
		for {
			hasMessage, _, _ := signInPeekMessageW.Call(uintptr(unsafe.Pointer(&message)), 0, 0, 0, 1)
			if hasMessage == 0 {
				break
			}
			_, _, _ = signInTranslateMessage.Call(uintptr(unsafe.Pointer(&message)))
			_, _, _ = signInDispatchMessageW.Call(uintptr(unsafe.Pointer(&message)))
		}
		if signInWindowClosed.Load() && !closed {
			closed = true
			cancel()
		}
		select {
		case task := <-tasks:
			task.fn()
			close(task.done)
		case err = <-done:
			signInErr = err
			finished = true
		default:
			time.Sleep(8 * time.Millisecond)
		}
	}
	if !closed {
		_, _, _ = signInDestroyWindow.Call(hwnd)
	}
	if signInErr == nil {
		_ = json.NewEncoder(os.Stdout).Encode(map[string]any{"ok": true})
		return 0
	}
	code := nativeinstall.AuthErrorCode(signInErr)
	var native *nativeinstall.Error
	if errors.As(signInErr, &native) {
		code = native.Code
	}
	if errors.Is(signInErr, context.Canceled) || signInWindowClosed.Load() {
		code = "ERR_CANCELED"
	}
	_ = json.NewEncoder(os.Stdout).Encode(map[string]any{"error": code, "detail": signInErr.Error()})
	return 1
}
