#!/bin/sh
fail=0
out=$(mktemp)
trap 'rm -f "$out"' EXIT
symbolizer=${LLVM:+$LLVM/}llvm-symbolizer

# boot <bootargs> [keystrokes]: keystrokes are typed once the kernel is up.
QEMU="qemu-system-aarch64 -machine virt -cpu cortex-a53 -smp 4 -m 512M -nographic -kernel build/Image"

boot() {
    # $! must be qemu itself, so it is the last command of each pipeline.
    if [ -n "${2:-}" ]; then
        (sleep 1; printf '%b' "$2") | $QEMU -append "$1" > "$out" 2>&1 &
    else
        $QEMU -append "$1" < /dev/null > "$out" 2>&1 &
    fi
    pid=$!
    # Stop as soon as the kernel finishes booting or panics, else after 8s.
    for _ in $(seq 80); do
        grep -q -e "boot complete" -e "KERNEL PANIC" "$out" 2>/dev/null && break
        kill -0 "$pid" 2>/dev/null || break
        sleep 0.1
    done
    sleep 0.2
    kill "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
    cat "$out"
}

check() {
    name=$1
    shift
    for pat in "$@"; do
        if ! grep -q -- "$pat" "$out"; then
            echo "FAIL ($name): missing '$pat'"
            fail=1
        fi
    done
}

boot ""
check boot "pyrene booting" "pl011 @ 0x0000000009000000, irq 33" "cpus: *4" "(512 MiB)" \
    "mmu: *on" "gic: *dist 0x0000000008000000" "timer: *virtual, irq 27" "100 Hz tick" \
    "psci: *hvc, version" "smp: *4 cpus online" \
    "hello from user space, pid 1" "init: hello exited with 42" "boot complete"

boot "selftest=user"
check user "selftest user: hello exited with 42" "selftest user: ok"

boot "selftest=syscalls init=nope"
check syscalls "syscalls: ok so far" "selftest syscalls: 0 failures" "selftest syscalls: ok" \
    "init: no program called nope"

boot "selftest=ufault"
check ufault "fault_null\[1\]: killed" "translation fault, level 2, read" \
    "fault_kernel\[2\]: killed" "fault_wtext\[3\]: killed" "fault_xdata\[4\]: killed" \
    "fault_udf\[5\]: killed by sync (el0 64) (unknown reason)" "fault_stack\[6\]: killed" \
    "selftest ufault: ok"

boot "selftest=isolate"
check isolate "isolate: pid 6 ran on cpu mask" "selftest isolate: ok"

boot "init=fault_null"
check init-fault "init: fault_null exited with -1" "boot complete"

boot "init=sh" 'help\nhello\nnope\nfault_null\nexit\n'
check sh "pyrene sh, type help" "builtins: help, exit" "\[hello exited with 42\]" \
    "sh: nope: not found" "\[fault_null exited with -1\]" "init: sh exited with 0" \
    "boot complete"

boot "selftest=ipi"
check ipi "cpu 1 answered" "cpu 2 answered" "cpu 3 answered" "selftest ipi: ok"

boot "selftest=timer"
check timer "selftest timer: ok"

boot "selftest=wx"
check wx "exception: sync (el1h)" "ec 0x25 data abort" \
    "fault: permission fault, level 3, write" "KERNEL PANIC: unhandled exception"

boot "selftest=nx"
check nx "exception: sync (el1h)" "ec 0x21 instruction abort" \
    "fault: permission fault, level 3, fetch" "KERNEL PANIC: unhandled exception"

boot "selftest=unmapped"
check unmapped "ec 0x25 data abort" "far: 0x0000000000001000" \
    "fault: translation fault, level 2, read"

boot "selftest=pmm"
check pmm "bootargs: *selftest=pmm" "selftest pmm: ok"
if grep -q "KERNEL PANIC" "$out"; then
    echo "FAIL (pmm): kernel panicked"
    fail=1
fi
free=$(sed -n 's/.*memory: *\([0-9]*\) KiB free of \([0-9]*\) KiB.*/\1 \2/p' "$out")
if [ -z "$free" ] || [ "${free% *}" -ge "${free#* }" ]; then
    echo "FAIL (pmm): kernel image not reserved ($free)"
    fail=1
fi

boot "selftest=brk"
check brk "bootargs: *selftest=brk" "exception: sync (el1h)" "ec 0x3c brk, iss 0x0000042" \
    "x30: " "backtrace:" "KERNEL PANIC: unhandled exception"

check_backtrace() {
    name=$1
    shift
    pcs=""
    for a in $(sed -n '/backtrace:/,/^$/p' "$out" | grep -o '0x[0-9a-f]*'); do
        [ -n "$pcs" ] && a=$(printf '0x%x' $((a - 4)))
        pcs="$pcs $a"
    done
    frames=$("$symbolizer" --obj=build/kernel.elf --functions=short $pcs | \
        grep -v -e : -e '^$' | tr '\n' ' ')
    echo "backtrace symbols ($name): $frames"
    for fn in "$@"; do
        case " $frames " in
        *" $fn "*) ;;
        *) echo "FAIL ($name): '$fn' not in backtrace"; fail=1 ;;
        esac
    done
}

check_backtrace brk selftest_brk kernel_main

boot "selftest=threads"
check threads "selftest threads: ok"

boot "selftest=smp"
check smp "threads ran on 4 of 4 cpus" "selftest smp: ok"

boot "selftest=wakeup"
check wakeup "selftest wakeup: ok"

boot "selftest=preempt"
check preempt "5 spinners on 4 cpus" "selftest preempt: ok"

boot "selftest=sleep"
check sleep "selftest sleep: woke in order bca" "selftest sleep: ok"

boot "selftest=thread-brk"
check thread-brk "on cpu [0-9]* in thread 1 (brk)" "ec 0x3c brk" "KERNEL PANIC: unhandled exception"
check_backtrace thread-brk selftest_brk thread_start

if [ "$fail" -eq 0 ]; then
    echo "itest: PASS"
fi
exit "$fail"
