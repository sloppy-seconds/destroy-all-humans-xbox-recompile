# Where does the recompiler actually fault, in top-down mode?
#
# All the record-array analysis (0x8207C800, the page allocator, the dispatcher) was done in BOTTOM-UP
# mode. The top-down port shifts every contiguous address, and ground truth says top-down is the mode
# that matches hardware -- so the old fault site is not necessarily the current one. Before diffing
# anything against xemu we need the crash re-identified under the mode we now ship.
#
# Generated-code functions are named after the guest address they implement, so a host backtrace reads
# straight as a guest address: sub_000XXXXX is guest 0x000XXXXX.
set confirm off
set pagination off
handle SIGSEGV stop nopass
# No SIG31/32/33 handling: gdb wants those by name, not number, and the recompiler's threads use
# glibc's internal realtime signals anyway. Listing them made gdb abort the script with
# "Unrecognized or ambiguous flag word: SIG31" before the program ever started.
run
printf "\n===== FAULT =====\n"
bt 14
printf "--- frame args ---\n"
info args
info registers eax ebx ecx edx esi edi esp eip
printf "--- guest memory at esp (stack top) ---\n"
x/8xw $esp
printf "--- return address chain on guest stack ---\n"
x/12xw $esp
