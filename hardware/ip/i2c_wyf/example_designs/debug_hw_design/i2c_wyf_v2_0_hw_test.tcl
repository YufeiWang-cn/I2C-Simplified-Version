# In Hardware Manager, take exclusive access and reset the JTAG AXI master
# as shown by design.tcl. Source this file, then call i2c_wyf_hw_test with
# the byte base address printed by design.tcl. Only TX0 is written.
namespace eval i2c_wyf_debug {
    proc word {raw} {
        if {![regexp -nocase {^(?:0x)?([0-9a-f]{1,8})$} [string trim $raw] -> digits]} {
            error "Unexpected AXI data: $raw"
        }
        scan $digits %x value
        return [format %08X $value]
    }

    # Keep the first error code and stack when cleanup or restoration also fails.
    proc report_failure {detail detail_options code result options} {
        if {$code} {
            append result "\n$detail"
        } else {
            set options $detail_options
            set result $detail
        }
        dict append options -errorinfo "\n$detail"
        return -options $options $result
    }

    proc access {master address {data ""}} {
        # Create a unique transaction, then dispose only of that transaction.
        # Restoration must use a fresh name even on a coarse clock.
        variable serial
        set name wyf_[pid]_[clock clicks]_[incr serial]
        if {[llength [get_hw_axi_txns -quiet $name]]} {
            error "AXI transaction name already in use: $name"
        }
        set addr [format %08X $address]
        # A name check alone cannot prove ownership. If creation fails,
        # a transaction with this name may belong to another caller.
        set code [catch {
            if {$data eq ""} {
                create_hw_axi_txn $name $master -type read -address $addr
            } else {
                create_hw_axi_txn $name $master -type write -address $addr -data [word $data]
            }
        } result options]
        if {$code} {
            report_failure "Transaction $name may remain: ownership unknown, no deletion attempted" \
                {} $code $result $options
        }
        # Resolve the created name exactly once. Never infer ownership
        # from a later lookup after an ambiguous or failed operation.
        set created $result
        set code [catch {
            set txn [get_hw_axi_txns $name]
            if {[llength $txn] != 1 || [lindex $txn 0] ne $created} {
                error "Expected one AXI transaction matching creation: $name"
            }
        } result options]
        if {$code} {
            report_failure "Transaction $name may remain: ownership unknown, no deletion attempted" \
                {} $code $result $options
        }
        set code [catch {
            run_hw_axi $txn
            if {$data eq ""} {word [get_property DATA $txn]}
        } result options]
        # An error can be reported after removal. A same-name object
        # found on retry could belong to someone else. Never delete twice.
        if {[catch {delete_hw_axi_txn $txn} reason cleanup_options]} {
            set detail "AXI transaction cleanup failed for $name: $reason"
            append detail "\nTransaction $name may remain: check ownership in Hardware Manager"
            report_failure $detail $cleanup_options $code $result $options
        }
        if {$code} {return -options $options $result}
        return $result
    }
}

proc i2c_wyf_hw_test {base {master_name hw_axi_1}} {
    if {![string is entier -strict $base] || $base < 0 ||
        $base > 0xfffff000 || ($base & 0xfff)} {
        error "Expected a 4 KiB aligned 32-bit base address, got $base"
    }
    set master [get_hw_axis -quiet $master_name]
    if {[llength $master] != 1} {error "Expected one JTAG AXI master: $master_name"}
    set version [i2c_wyf_debug::access $master [expr {$base + 0x2c}]]
    if {$version ne "00020000"} {error "Expected i2c_wyf v2.0, got $version"}
    set addr [expr {$base + 0x40}]
    set saved [i2c_wyf_debug::access $master $addr]
    set confirmed [i2c_wyf_debug::access $master $addr]
    if {$saved ne $confirmed} {
        error "AXI TX0 snapshot mismatch: read $saved then $confirmed, no write issued"
    }
    # Exercise both polarities of every bit, even if a persistent read
    # fault made the two snapshots agree. Neither word should equal TX0.
    set patterns {ABCD1234 5432EDCB}
    if {$saved in $patterns} {set patterns {A55AA55A 5AA55AA5}}
    # The five masks encode each bit position (0..31) in binary.
    # A bit that always follows another must differ in at least one read.
    # Invert an entire mask if necessary so even a dropped final restore
    # is observable when the original TX0 word happens to be a mask.
    foreach mask {AAAAAAAA CCCCCCCC F0F0F0F0 FF00FF00 FFFF0000} {
        if {$mask eq $saved} {
            scan $mask %x bits
            set mask [format %08X [expr {$bits ^ 0xffffffff}]]
        }
        lappend patterns $mask
    }
    # Complementary bit positions can have opposite values in every
    # mask above. A uniform word exposes a bit that tracks the inverse
    # of another. Keep the final test word distinct from the snapshot.
    if {$saved eq "00000000"} {
        lappend patterns FFFFFFFF
    } else {
        lappend patterns 00000000
    }
    set code [catch {
        foreach expected $patterns {
            i2c_wyf_debug::access $master $addr $expected
            set actual [i2c_wyf_debug::access $master $addr]
            if {$actual ne $expected} {
                error "AXI readback mismatch: expected $expected, got $actual. Reload TX0 before use."
            }
        }
    } result options]
    # A completed write need not have changed TX0. Verify restoration even
    # after a pattern failure, preserving the original error if both fail.
    set restore_code [catch {
        i2c_wyf_debug::access $master $addr $saved
        set restored [i2c_wyf_debug::access $master $addr]
        if {$restored ne $saved} {
            error "expected $saved, got $restored"
        }
    } restore_result restore_options]
    if {$restore_code} {
        i2c_wyf_debug::report_failure "AXI TX0 restore failed: $restore_result" \
            $restore_options $code $result $options
    }
    if {$code} {return -options $options $result}
    puts "PASS i2c_wyf AXI TX0 readback and restore"
}
