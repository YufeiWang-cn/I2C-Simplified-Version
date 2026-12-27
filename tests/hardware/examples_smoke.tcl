# Run with tclsh. These stand-ins check Tcl arguments and failure handling;
# they do not simulate Vivado IP generation or an actual JTAG connection.
set root [file normalize [file join [file dirname [info script]] .. ..]]
set ip [file join $root hardware ip i2c_wyf]
set examples [file join $ip example_designs]
set hw [file join $examples debug_hw_design]

proc check {condition message} {
    if {![uplevel 1 [list expr $condition]]} {error $message}
}

set calls {}
set loaded {}
proc record {cmd args} {
    lappend ::calls [linsert $args 0 $cmd]
    switch -- $cmd {
        current_board_part {return {}}
        get_filesets {return i2c_wyf_bfm}
        get_files {
            if {[lsearch -exact $args -of_objects] >= 0} {
                check {[llength $args] == 3} "Do not mix -of_objects and patterns"
                return $::loaded
            }
            if {[lindex $args 0] eq "*.bd"} {return {}}
        }
        add_files {
            set path [lindex $args end 0]
            check {[file isfile $path]} "Missing source: $path"
            lappend ::loaded $path
        }
        get_property {
            switch -- [lindex $args 0] {
                OFFSET {return 0x43C00000}
                ip_repo_paths {return [list "Other IP"]}
                POLARITY {return ACTIVE_HIGH}
            }
        }
        get_bd_addr_segs {return mapped_segment}
        current_project {return demo}
    }
    return [lindex $args end]
}
foreach cmd {
    create_fileset get_filesets get_files set_property get_property add_files
    update_compile_order launch_simulation current_project update_ip_catalog
    create_bd_design create_bd_cell get_bd_cells current_board_part create_bd_port
    get_bd_pins get_bd_ports connect_bd_net connect_bd_intf_net get_bd_intf_pins
    assign_bd_address get_bd_addr_spaces get_bd_addr_segs validate_bd_design
    save_bd_design make_wrapper import_files
} {
    interp alias {} $cmd {} record $cmd
}
proc expect_call {args} {
    check {[lsearch -exact $::calls $args] >= 0} "Missing call: $args"
}
source [file join $examples bfm_design design.tcl]
expect_call launch_simulation -simset i2c_wyf_bfm -mode behavioral
expect_call set_property top i2c_wyf_v2_0_tb i2c_wyf_bfm
set expected [glob [file join $ip rtl *.v] [file join $ip rtl axi *.v]]
lappend expected [file join $examples bfm_design i2c_wyf_v2_0_tb.v]
check {[lsort $expected] eq [lsort $loaded]} "Incorrect BFM source list"

# Capture the commands printed for a new Hardware Manager session.
set hints {}
rename puts console_puts
proc puts {line} {lappend ::hints $line}
source [file join $hw design.tcl]
rename puts {}
rename console_puts puts
check {[lrange $hints end-2 end] eq [list {reset_hw_axi [get_hw_axis hw_axi_1]} \
    [list source -notrace $hw_test_file] [list i2c_wyf_hw_test $base hw_axi_1]]} "Missing master reset or test command"
expect_call set_property ip_repo_paths [list $ip "Other IP"] demo
expect_call set_property CONFIG.CLK_HZ 100000000 i2c_wyf_0
expect_call set_property CONFIG.CLKOUT1_REQUESTED_OUT_FREQ 100.000 sys_clk_0
check {$base == 0x43C00000} "Wrong debug base address"

# Preserve an unrelated transaction in every case. A failed -quiet query
# can return an empty result even if the corresponding object exists.
set txns [dict create unrelated {}]
proc get_hw_axis {args} {return [lindex $args end]}
proc get_hw_axi_txns {args} {
    set name [lindex $args end]
    check {[string match wyf_* $name]} "Expected an exact generated transaction name"
    if {$name eq $::cleanup_name} {incr ::after_cleanup}
    set quiet [expr {[lindex $args 0] eq "-quiet"}]
    if {![dict exists $::txns $name]} {
        if {$::mode eq "preexisting"} {dict set ::txns $name foreign}
        return [dict keys $::txns $name]
    }
    incr ::lookups
    switch -- $::mode {
        lookup_failed {if {$::lookups == 1} {return {}}}
        lookup_error {if {$::lookups == 1} {error "Lookup timeout" {} {AXI LOOKUP}}}
        persistent_lookup - cleanup_lookup {
            if {$::mode eq "persistent_lookup" || $name eq $::cleanup_name} {
                if {$quiet} {return {}}
                error "Lookup timeout" {} {AXI LOOKUP}
            }
        }
        ambiguous {return [list $name unrelated]}
        wrong_object {return unrelated}
        replaced {if {$name eq $::cleanup_name} {return unrelated}}
    }
    return [dict keys $::txns $name]
}
proc create_hw_axi_txn {name master args} {
    check {$master eq "hw_axi_1" && ![dict exists $::txns $name]} "Invalid AXI transaction"
    incr ::creates
    if {$::mode eq "collision"} {
        # The name was free at preflight. It now belongs to another caller.
        dict set ::txns $name foreign
        error "Name already taken" {} {AXI CREATE}
    }
    dict set ::txns $name $args
    if {$::mode eq "partial_create"} {error "Create failed after allocating" {} {AXI CREATE}}
    if {$::mode eq "wrong_created"} {return unrelated}
    return $name
}
proc delete_hw_axi_txn {name} {
    incr ::deletes
    check {$name ne "unrelated" && [dict exists $::txns $name] && [dict get $::txns $name] ne "foreign"} "Deleting an unrelated transaction"
    # Fail cleanup of the first pattern read only. A timeout may happen
    # before or after removal, and a bus failure can coincide with it.
    if {$::writes == 1 && [dict get $::txns $name -type] eq "read" &&
        $::mode in {cleanup_only cleanup_after stuck_cleanup read_cleanup triple_fault cleanup_lookup replaced reused}} {
        set ::cleanup_name $name
        incr ::cleanup_attempts
        if {$::mode in {cleanup_after reused}} {dict unset ::txns $name}
        # Removal took effect but timed out. A different caller reused
        # the identical name before the first command returned.
        if {$::mode eq "reused"} {dict set ::txns $name foreign}
        if {$::cleanup_attempts == 1 || $::mode eq "stuck_cleanup"} {
            error "Delete timeout" {} {AXI DELETE}
        }
    }
    dict unset ::txns $name
}
proc run_hw_axi {name} {
    incr ::runs
    set txn [dict get $::txns $name]
    set addr [dict get $txn -address]
    if {[dict get $txn -type] eq "write"} {
        check {$addr eq "43C00040"} "Only TX0 may be written"
        set data [dict get $txn -data]
        incr ::writes
        lappend ::payloads $data
        if {$data eq $::snapshot} {
            set ::restoring 1
            switch -- $::mode {
                drop_restore - double_fault - triple_fault {return}
                failed_restore_write {error "Write timeout"}
            }
        } elseif {$::mode eq "drop_second" && $::writes == 2} {
            return
        }
        set ::tx $data
    } elseif {$addr eq "43C0002C"} {
        set ::response 0x00020000
        if {$::mode eq "wrong_version"} {set ::response 00000001}
    } else {
        check {$addr eq "43C00040"} "Unexpected read address"
        set ::response $::tx
        if {$::mode eq "stuck"} {
            scan $::tx %x value
            set ::response [format %08X [expr {($value & ~$::mask) | $::forced}]]
        }
        if {$::mode in {coupled inverted}} {
            scan $::tx %x value
            set from [expr {(($value >> $::source_bit) & 1) ^ ($::mode eq "inverted")}]
            set ::response [format %08X [expr {($value & ~$::mask) | ($from * $::mask)}]]
        }
        if {!$::writes} {
            incr ::snapshot_reads
            if {($::mode eq "bad_first" && $::snapshot_reads == 1) ||
                ($::mode eq "bad_second" && $::snapshot_reads == 2)} {
                set ::response 12345679
            }
            if {$::mode eq "failed_second" && $::snapshot_reads == 2} {error "Snapshot timeout"}
        } elseif {$::restoring} {
            incr ::restore_reads
            if {$::mode eq "failed_restore_read"} {error "Read timeout"}
        } else {
            incr ::pattern_reads
            switch -- $::mode {
                lowercase {set ::response [string tolower $::tx]}
                mismatch {set ::response DEADBEEF}
                unknown {set ::response "abcdX234"}
                second_read {if {$::writes == 2} {error "Second read timeout"}}
                failed_read - double_fault - read_cleanup - triple_fault {
                    error "Transport failure" {} {AXI READ}
                }
            }
        }
    }
}
rename get_property record_property
proc get_property {key obj} {
    check {$key eq "DATA" && [dict exists $::txns $obj]} "Invalid data query"
    return $::response
}
source $hw_test_file
proc reset_case {initial} {
    set ::tx $initial
    set ::snapshot $initial
    set ::payloads {}
    set ::cleanup_name ""
    foreach count {lookups creates runs deletes writes restoring restore_reads snapshot_reads pattern_reads cleanup_attempts after_cleanup} {
        set ::$count 0
    }
}
# Simulate a coarse clock for all calls, including a restore immediately
# after an uncertain deletion. A new access must not reuse the old name.
rename clock system_clock
proc clock {subcommand args} {
    if {$subcommand eq "clicks"} {return 123}
    return [system_clock $subcommand {*}$args]
}
set cases 0
foreach {mode failure} {
    bad_first {AXI TX0 snapshot mismatch*}
    bad_second {AXI TX0 snapshot mismatch*}
    failed_second {Snapshot timeout}
    preexisting {AXI transaction name already in use:*}
    collision {Name already taken*may remain*ownership unknown*}
    partial_create {Create failed after allocating*may remain*ownership unknown*}
    lookup_failed {Expected one AXI transaction*may remain*ownership unknown*}
    lookup_error {Lookup timeout*may remain*ownership unknown*}
    persistent_lookup {Lookup timeout*may remain*ownership unknown*}
    ambiguous {Expected one AXI transaction*may remain*ownership unknown*}
    wrong_object {Expected one AXI transaction*may remain*ownership unknown*}
    wrong_created {Expected one AXI transaction*may remain*ownership unknown*}
    cleanup_only {AXI transaction cleanup failed*Delete timeout*may remain*}
    cleanup_after {AXI transaction cleanup failed*Delete timeout*may remain*}
    stuck_cleanup {AXI transaction cleanup failed*Delete timeout*may remain*}
    cleanup_lookup {AXI transaction cleanup failed*Delete timeout*may remain*}
    replaced {AXI transaction cleanup failed*Delete timeout*may remain*}
    reused {AXI transaction cleanup failed*Delete timeout*may remain*}
    read_cleanup {Transport failure*AXI transaction cleanup failed*Delete timeout*may remain*}
    triple_fault {Transport failure*AXI transaction cleanup failed*Delete timeout*AXI TX0 restore failed*}
    drop_restore {AXI TX0 restore failed: expected 12345678, got 00000000}
    failed_restore_write {AXI TX0 restore failed: Write timeout}
    failed_restore_read {AXI TX0 restore failed: Read timeout}
    double_fault {Transport failure*AXI TX0 restore failed: expected 12345678, got ABCD1234}
    uppercase {} lowercase {} wrong_version {Expected i2c_wyf v2.0*}
    saved_first {} saved_second {} saved_mask {} saved_zero {} saved_ones {}
    mismatch {AXI readback mismatch*} unknown {Unexpected AXI data*}
    failed_read {Transport failure}
    drop_second {AXI readback mismatch: expected 5432EDCB, got ABCD1234*}
    second_read {Second read timeout}
} {
    incr cases
    set patterns {ABCD1234 5432EDCB}
    switch -- $mode {
        saved_first  {reset_case ABCD1234; set patterns {A55AA55A 5AA55AA5}}
        saved_second {reset_case 5432EDCB; set patterns {A55AA55A 5AA55AA5}}
        saved_mask   {reset_case FFFF0000}
        saved_zero   {reset_case 00000000}
        saved_ones   {reset_case FFFFFFFF}
        default {reset_case 12345678}
    }
    lappend patterns AAAAAAAA CCCCCCCC F0F0F0F0 FF00FF00
    if {$mode eq "saved_mask"} {lappend patterns 0000FFFF} else {lappend patterns FFFF0000}
    if {$mode eq "saved_zero"} {lappend patterns FFFFFFFF} else {lappend patterns 00000000}
    set code [catch {i2c_wyf_hw_test $base} result options]
    check {$code == ($failure ne "")} "Unexpected result for $mode: $result"
    if {$code} {check {[string match $failure $result]} "Wrong error for $mode: $result"}
    if {[string match "*restore failed*" $failure]} {
        check {[string match "*AXI TX0 restore failed*" [dict get $options -errorinfo]]} "Missing restore error"
    }
    if {$mode in {double_fault read_cleanup triple_fault}} {
        check {[dict get $options -errorcode] eq "AXI READ"} "Original error lost"
    }
    if {$mode in {collision partial_create}} {
        check {[dict get $options -errorcode] eq "AXI CREATE"} "Create error lost"
    }
    if {$mode in {lookup_error persistent_lookup}} {
        check {[dict get $options -errorcode] eq "AXI LOOKUP"} "Lookup error lost"
    }
    if {[string match "*cleanup failed*" $failure]} {
        check {[string match "*AXI transaction cleanup failed*" [dict get $options -errorinfo]]} "Missing cleanup error"
        check {$cleanup_attempts == 1 && !$after_cleanup} "Revisited an uncertain transaction in $mode"
        check {[string first $cleanup_name $result] >= 0} "Missing cleanup transaction name"
        if {$mode ni {read_cleanup triple_fault}} {
            check {[dict get $options -errorcode] eq "AXI DELETE"} "Cleanup error lost"
        }
    }
    set uncertain [expr {$mode in {lookup_failed lookup_error persistent_lookup ambiguous wrong_object wrong_created}}]
    set unowned [expr {$uncertain || $mode in {preexisting collision partial_create}}]
    if {$unowned || ($cleanup_attempts && $mode ne "cleanup_after")} {
        set leaked [dict keys $txns wyf_*]
        check {[llength $leaked] == 1 && [string first $leaked $result] >= 0} "Missing transaction name"
        if {$mode in {preexisting collision reused}} {
            check {[dict get $txns $leaked] eq "foreign"} "Foreign object removed or overwritten"
        }
        dict unset txns $leaked
    }
    if {$unowned} {
        check {!$deletes && !$runs} "Unverified transaction accessed"
        check {$creates == ($mode ne "preexisting")} "Unexpected create count"
        check {$lookups == $uncertain} "Unexpected second lookup for $mode"
    }
    check {[dict keys $txns] eq "unrelated"} "Transaction leaked or removed"
    set no_snapshot [expr {$unowned || $mode eq "wrong_version"}]
    set no_write [expr {$no_snapshot || $mode in {bad_first bad_second failed_second}}]
    check {$snapshot_reads == ($no_snapshot ? 0 : 2)} "Wrong snapshot read count for $mode"
    set first_failure [expr {$mode in {cleanup_only cleanup_after stuck_cleanup cleanup_lookup replaced reused read_cleanup triple_fault
                                     double_fault mismatch unknown failed_read}}]
    if {$first_failure} {set patterns [lrange $patterns 0 0]}
    if {$mode in {drop_second second_read}} {set patterns [lrange $patterns 0 1]}
    set expected [expr {$no_write ? {} : [linsert $patterns end $snapshot]}]
    check {$payloads eq $expected} "Wrong writes for $mode: $payloads"
    check {$pattern_reads == [llength $patterns] * !$no_write} "Wrong pattern read count for $mode"
    check {$restore_reads == (!$no_write && $mode ne "failed_restore_write")} "Wrong restore verification for $mode"
    set lost [expr {$mode in {drop_restore failed_restore_write double_fault triple_fault}}]
    check {$tx eq ($lost ? [lindex $patterns end] : $snapshot)} "Unexpected TX0 for $mode"
}
# A persistent read fault can corrupt the snapshot and restoration check
# identically. Inject each stuck-at polarity with the original bit opposite.
set mode stuck
foreach original {FFFFFFFF 00000000} {
    for {set bit 0} {$bit < 32} {incr bit} {
        reset_case $original
        set mask [expr {1 << $bit}]
        set forced [expr {$original eq "FFFFFFFF" ? 0 : $mask}]
        scan $original %x value
        set snapshot [format %08X [expr {$value ^ $mask}]]
        set code [catch {i2c_wyf_hw_test $base} result]
        check {$code == 1 && [string match "AXI readback mismatch*Reload TX0*" $result]} "Missed stuck bit $bit"
        check {$snapshot_reads == 2 && $restore_reads == 1 && $tx eq $snapshot} "Unexpected restore for bit $bit"
        check {[dict keys $txns] eq "unrelated"} "Stuck-bit test leaked a transaction"
    }
}
# Corrupt both snapshots in the same way. The tested word differs from
# the saved value at the destination, whether it copies or inverts a bit.
foreach mode {coupled inverted} {
    set pairs 0
    for {set bit 0} {$bit < 32} {incr bit} {
        set mask [expr {1 << $bit}]
        for {set source_bit 0} {$source_bit < 32} {incr source_bit} {
            if {$bit == $source_bit} {continue}
            incr pairs
            if {$mode eq "coupled"} {
                reset_case [format %08X $mask]
                set snapshot 00000000
            } else {
                reset_case 00000000
                set snapshot [format %08X $mask]
            }
            set code [catch {i2c_wyf_hw_test $base} result]
            check {$code == 1 && [string match "AXI readback mismatch*Reload TX0*" $result]} "Missed $mode bit $bit from $source_bit"
            check {$snapshot_reads == 2 && $restore_reads == 1 && $tx eq $snapshot} "Unexpected $mode restore"
            check {[dict keys $txns] eq "unrelated"} "Transaction leaked in $mode"
        }
    }
    check {$pairs == 992} "Incomplete $mode TX0 bit-pair sweep"
}
rename clock {}
rename system_clock clock
puts "PASS: Vivado example paths, BFM sources, $cases JTAG scenarios, 64 stuck bits, 992 direct and 992 inverted TX0 bit pairs"
