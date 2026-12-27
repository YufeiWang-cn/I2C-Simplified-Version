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

source [file join $hw design.tcl]
expect_call set_property ip_repo_paths [list $ip "Other IP"] demo
expect_call set_property CONFIG.CLK_HZ 100000000 i2c_wyf_0
expect_call set_property CONFIG.CLKOUT1_REQUESTED_OUT_FREQ 100.000 sys_clk_0
check {$base == 0x43C00000} "Wrong debug base address"

# Keep an unrelated transaction alive throughout every test.
set txns [dict create unrelated {}]
proc get_hw_axis {args} {return [lindex $args end]}
proc get_hw_axi_txns {args} {
    if {[llength $args] == 1 && [lindex $args 0] eq "-quiet"} {return [dict keys $::txns]}
    if {$::mode eq "lookup_failed" && [llength $args] == 1} {return {}}
    return [dict keys $::txns [lindex $args end]]
}
proc create_hw_axi_txn {name master args} {
    check {$master eq "hw_axi_1" && ![dict exists $::txns $name]} "Invalid AXI transaction"
    dict set ::txns $name $args
    if {$::mode eq "partial_create"} {error "Create failed after allocating"}
}
proc delete_hw_axi_txn {name} {
    check {$name ne "unrelated" && [dict exists $::txns $name]} "Deleting an unrelated transaction"
    # Fail cleanup of the pattern read only. A timeout may happen before
    # or after removal, and hardware transfer failure can coincide with it.
    if {$::writes == 1 && [dict get $::txns $name -type] eq "read" &&
        $::mode in {cleanup_only cleanup_after stuck_cleanup read_cleanup triple_fault}} {
        incr ::cleanup_attempts
        if {$::mode eq "cleanup_after"} {dict unset ::txns $name}
        if {$::cleanup_attempts == 1 || $::mode eq "stuck_cleanup"} {
            error "Delete timeout" {} {AXI DELETE}
        }
    }
    dict unset ::txns $name
}
proc run_hw_axi {name} {
    set txn [dict get $::txns $name]
    set addr [dict get $txn -address]
    if {[dict get $txn -type] eq "write"} {
        check {$addr eq "43C00040"} "Only TX0 may be written"
        incr ::writes
        if {$::writes == 2} {
            switch -- $::mode {
                drop_restore - double_fault - triple_fault {return}
                failed_restore_write {error "Write timeout"}
            }
        }
        set ::tx [dict get $txn -data]
    } elseif {$addr eq "43C0002C"} {
        set ::response 0x00020000
        if {$::mode eq "wrong_version"} {set ::response 00000001}
    } else {
        check {$addr eq "43C00040"} "Unexpected read address"
        set ::response $::tx
        if {!$::writes} {
            incr ::snapshot_reads
            if {($::mode eq "bad_first" && $::snapshot_reads == 1) ||
                ($::mode eq "bad_second" && $::snapshot_reads == 2)} {
                set ::response 12345679
            }
            if {$::mode eq "failed_second" && $::snapshot_reads == 2} {error "Snapshot timeout"}
        } elseif {$::writes == 1} {
            switch -- $::mode {
                lowercase {set ::response [string tolower $::tx]}
                mismatch {set ::response DEADBEEF}
                unknown {set ::response "abcdX234"}
                failed_read - double_fault - read_cleanup - triple_fault {
                    error "Transport failure" {} {AXI READ}
                }
            }
        } elseif {$::writes == 2} {
            incr ::restore_reads
            if {$::mode eq "failed_restore_read"} {error "Read timeout"}
        }
    }
}
rename get_property record_property
proc get_property {key obj} {
    check {$key eq "DATA" && [dict exists $::txns $obj]} "Invalid data query"
    return $::response
}
source $hw_test_file
foreach {mode failure} {
    bad_first {AXI TX0 snapshot mismatch*}
    bad_second {AXI TX0 snapshot mismatch*}
    failed_second {Snapshot timeout}
    partial_create {Create failed after allocating}
    lookup_failed {Expected one AXI transaction*}
    cleanup_only {AXI transaction cleanup failed*Delete timeout}
    cleanup_after {AXI transaction cleanup failed*Delete timeout}
    stuck_cleanup {AXI transaction cleanup failed*Delete timeout*may remain*}
    read_cleanup {Transport failure*AXI transaction cleanup failed*Delete timeout}
    triple_fault {Transport failure*AXI transaction cleanup failed*Delete timeout*AXI TX0 restore failed*}
    drop_restore {AXI TX0 restore failed: expected 12345678, got ABCD1234}
    failed_restore_write {AXI TX0 restore failed: Write timeout}
    failed_restore_read {AXI TX0 restore failed: Read timeout}
    double_fault {Transport failure*AXI TX0 restore failed: expected 12345678, got ABCD1234}
    uppercase {} lowercase {} wrong_version {Expected i2c_wyf v2.0*}
    mismatch {AXI readback mismatch*} unknown {Unexpected AXI data*}
    failed_read {Transport failure}
} {
    set tx 12345678
    set writes 0
    set restore_reads 0
    set snapshot_reads 0
    set cleanup_attempts 0
    set code [catch {i2c_wyf_hw_test $base} result options]
    check {$code == ($failure ne "")} "Unexpected result for $mode: $result"
    if {$code} {check {[string match $failure $result]} "Wrong error: $result"}
    if {[string match "*restore failed*" $failure]} {
        check {[string match "*AXI TX0 restore failed*" [dict get $options -errorinfo]]} "Missing restore error"
    }
    if {$mode in {double_fault read_cleanup triple_fault}} {
        check {[dict get $options -errorcode] eq "AXI READ"} "Original error lost"
    }
    if {[string match "*cleanup failed*" $failure]} {
        check {[string match "*AXI transaction cleanup failed*" [dict get $options -errorinfo]]} "Missing cleanup error"
        check {$cleanup_attempts == ($mode eq "cleanup_after" ? 1 : 2)} "Wrong cleanup count"
        if {$mode ni {read_cleanup triple_fault}} {
            check {[dict get $options -errorcode] eq "AXI DELETE"} "Cleanup error lost"
        }
    }
    if {$mode eq "stuck_cleanup"} {
        set leaked [dict keys $txns wyf_*]
        check {[llength $leaked] == 1 && [string first $leaked $result] >= 0} "Missing transaction name"
        dict unset txns $leaked
    }
    set lost [expr {$mode in {drop_restore failed_restore_write double_fault triple_fault}}]
    check {$tx eq ($lost ? "ABCD1234" : "12345678")} "Unexpected TX0 for $mode"
    set no_snapshot [expr {$mode in {wrong_version partial_create lookup_failed}}]
    set no_write [expr {$no_snapshot || $mode in {bad_first bad_second failed_second}}]
    check {$snapshot_reads == ($no_snapshot ? 0 : 2)} "Wrong snapshot read count for $mode"
    check {$writes == ($no_write ? 0 : 2)} "Wrong write count for $mode"
    check {$restore_reads == (!$no_write && $mode ne "failed_restore_write")} "Wrong restore verification for $mode"
    check {[dict keys $txns] eq "unrelated"} "Transaction leaked or removed"
}
puts "PASS: Vivado example paths, BFM sources, AXI TX0 snapshot, restore and transaction cleanup"
