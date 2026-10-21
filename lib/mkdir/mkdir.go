// Copyright (C) 2026 Jelius Basumatary <personal@jelius.dev>
// SPDX-License-Identifier: GPL-3.0-or-later

package main

/*
#include <stdlib.h>
#include <sys/types.h>
*/
import "C"
import (
    "errors"
    "os"
    "path/filepath"
    "syscall"
    "unsafe"
)

//export mkdir_p
func mkdir_p(path **C.char, mode C.mode_t, error **C.char) C.int {
    var pathSlice = unsafe.Slice(path, 1)
    var p = C.GoString(pathSlice[0])

    if len(p) > 0 && p[0] == '~' {
        var home = os.Getenv("HOME")
        if len(home) == 0 {
            var slice = unsafe.Slice(error, 1)
            slice[0] = C.CString("failed to expand tilde, could not get user home directory")
            return -1
        }

        p = filepath.Join(home, p[1:])
        var oldPtr = pathSlice[0]
        pathSlice[0] = C.CString(p)
        C.free(unsafe.Pointer(oldPtr))
    }

    var err = os.MkdirAll(p, os.FileMode(mode))
    if err != nil {
        if errno, ok := errors.AsType[syscall.Errno](err); ok {
            return C.int(errno)
        }

        var slice = unsafe.Slice(error, 1)
        slice[0] = C.CString(err.Error())
        return -1
    }
    return 0
}

func main() {}

