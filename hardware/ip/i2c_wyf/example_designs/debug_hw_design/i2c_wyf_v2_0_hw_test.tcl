# Source this file in Hardware Manager, then call i2c_wyf_hw_test with
# the byte base address printed by design.tcl. Only TX0 is written.
namespace eval i2c_wyf_debug {
    proc word {raw} {
        if {![regexp -nocase {^(?:0x)?([0-9a-f]{1,8})$} [string trim $raw] -> digits]} {
            error "Unexpected AXI data: $raw"
        }
        scan $digits %x value
        return [format %08X $value]
    }

    proc access {master address {data ""}} {
        # Create a unique transaction, then dispose only of that transaction.
        set name wyf_[pid]_[clock clicks]
        if {[llength [get_hw_axi_txns -quiet $name]]} {
            error "AXI transaction name already in use: $name"
        }
        set addr [format %08X $address]
        if {$data eq ""} {
            create_hw_axi_txn $name $master -type read -address $addr
        } else {
            create_hw_axi_txn $name $master -type write -address $addr -data [word $data]
        }
        set txn [get_hw_axi_txns $name]
        set code [catch {
            run_hw_axi $txn
            if {$data eq ""} {word [get_property DATA $txn]}
        } result options]
        delete_hw_axi_txn $txn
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
    set expected ABCD1234
    if {$saved eq $expected} {set expected 5432EDCB}
    set code [catch {
        i2c_wyf_debug::access $master $addr $expected
        set actual [i2c_wyf_debug::access $master $addr]
        if {$actual ne $expected} {
            error "AXI readback mismatch: expected $expected, got $actual"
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
        set detail "AXI TX0 restore failed: $restore_result"
        if {!$code} {
            dict append restore_options -errorinfo "\n$detail"
            return -options $restore_options $detail
        }
        append result "\n$detail"
        dict append options -errorinfo "\n$detail"
    }
    if {$code} {return -options $options $result}
    puts "PASS i2c_wyf AXI TX0 readback and restore"
}
