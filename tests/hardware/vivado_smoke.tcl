# Exercise both branches without requiring a Vivado installation.
# Stub calls record Tcl arguments; they do not model vendor IP or timing.
set checkout [file normalize [file join [file dirname [info script]] .. ..]]
set constraints [file join $checkout hardware boards pynq-z1]
set source_path [file join $constraints create_project.tcl]
proc invoke {name args} {
    lappend ::calls [linsert $args 0 $name]
    switch -- $name {
        get_board_parts {return xilinx.com:pynq-z1:part0:1.0}
        get_pins {
            if {$::fail eq "no_pin"} {return {}}
            return {design/PS7_i/FCLKCLK[0]}
        }
        get_clocks {
            if {$::fail eq "no_clock"} {return {}}
            if {$::fail eq "two_clocks"} {return {fclk0 other}}
            return fclk0
        }
        get_cells {
            if {$::fail eq "no_registers"} {return {}}
            return {ff1 ff2}
        }
        all_registers {
            if {$::fail eq "no_registers"} {return {}}
            if {$::fail eq "unclocked"} {return {ff1}}
            return {ff1 ff2}
        }
        filter {return [lindex $args 0]}
        get_timing_paths {
            set kind [lindex $args 1]
            if {[lsearch -exact $args -slack_lesser_than] >= 0} {
                if {$::fail eq "global_$kind"} {return violation}
                return {}
            }
            if {$::fail eq "empty_$kind"} {return {}}
            return worst_$kind
        }
        get_property {
            set obj [lindex $args end]
            switch -- [lindex $args 0] {
                PROGRESS {return [expr {$obj eq $::fail ? "0%" : "100%"}]}
                PERIOD {
                    if {$::fail eq "wrong_period"} {return 8.000}
                    if {$::fail eq "empty_period"} {return {}}
                    return 10.000
                }
                SLACK {
                    if {$::fail eq $obj} {return -0.001}
                    if {$::fail eq "missing_slack"} {return {}}
                    if {$::fail eq "infinite"} {return Inf}
                    if {$::fail eq "not_numeric"} {return N/A}
                    return 0.000
                }
                default {error "Unexpected property: $args"}
            }
        }
        make_wrapper {return design_1_wrapper.v}
        default {return [lindex $args end]}
    }
}
foreach function {
    get_board_parts create_project current_project set_property update_ip_catalog
    get_ipdefs create_bd_design create_bd_cell apply_bd_automation get_bd_pins
    connect_bd_net connect_bd_intf_net get_bd_intf_pins create_bd_port assign_bd_address
    get_bd_addr_spaces get_bd_addr_segs validate_bd_design save_bd_design get_files
    generate_target add_files make_wrapper current_fileset update_compile_order
    launch_runs wait_on_run get_runs get_property open_run report_io report_timing_summary
    report_clocks report_drc check_timing get_pins get_clocks get_cells all_registers
    filter get_timing_paths write_hw_platform
} {
    interp alias {} $function {} invoke $function
}

proc check {expected} {
    if {[lsearch -exact $::calls $expected] == -1} {error "Missing command: $expected"}
}
set fail none
foreach test {{project 100000 1} {build 400000 2}} {
    set calls {}
    set argv [concat $test [list [file join [pwd] "mock target [pid]"]]]
    source $source_path
    check [list set_property -dict [list CONFIG.CLK_HZ 100000000 CONFIG.I2C_HZ [lindex $test 1]] i2c_wyf_0]
    check [list set_property ip_repo_paths [list [file join $checkout hardware ip i2c_wyf]] {}]
    check [list add_files -fileset constrs_1 -norecurse [file join $constraints i2c.xdc]]
    check {create_bd_port -dir IO sda}
    check {assign_bd_address -target_address_space processing_system7_0/Data -offset 0x43C00000 -range 4K i2c_wyf_0/S00_AXI/S00_AXI_reg}
    check {connect_bd_net i2c_wyf_0/irq irqs/In0}
    if {[lindex $test 2] == 2} {
        check [list add_files -fileset constrs_1 -norecurse [file join $constraints second.xdc]]
        check {create_bd_port -dir IO scl_1}
        check {connect_bd_net i2c_wyf_1/irq irqs/In1}
        check {launch_runs synth_1}
        check {wait_on_run synth_1}
        check {launch_runs impl_1 -to_step write_bitstream}
        check {wait_on_run impl_1}
        check {assign_bd_address -target_address_space processing_system7_0/Data -offset 0x43C10000 -range 4K i2c_wyf_1/S00_AXI/S00_AXI_reg}
        check [list report_io -file [file join $out io.rpt]]
        check [list report_clocks -file [file join $out clocks.rpt]]
        check [list check_timing -verbose -file [file join $out coverage.rpt]]
        check [list report_timing_summary -report_unconstrained -file [file join $out timing.rpt]]
        check [list report_drc -file [file join $out drc.rpt]]
        check {get_pins -hierarchical -filter {REF_PIN_NAME == "FCLKCLK[0]"}}
        check {get_clocks -of_objects {design/PS7_i/FCLKCLK[0]}}
        check {get_property PERIOD fclk0}
        check {get_cells -hierarchical -filter {REF_NAME =~ FD*}}
        check {all_registers -clock fclk0}
        check {filter {ff1 ff2} {REF_NAME =~ FD*}}
        foreach kind {max min} {
            check [list get_timing_paths -delay_type $kind -from fclk0 -to fclk0 -no_report_unconstrained -max_paths 1]
            check [list get_property SLACK worst_$kind]
            check [list get_timing_paths -delay_type $kind -slack_lesser_than 0 -no_report_unconstrained -max_paths 1]
        }
        check [list write_hw_platform -fixed -include_bit [file join $out tof.xsa]]
    } elseif {[lsearch -glob $calls {write_hw_platform *}] != -1} {
        error "Project mode unexpectedly exported hardware"
    }
}
foreach {fail reason} {
    synth_1        {Synthesis failed}
    impl_1         {Implementation failed}
    no_pin         {Expected one PS7 FCLK0 pin*}
    no_clock       {Expected one FCLK0 clock*}
    two_clocks     {Expected one FCLK0 clock*}
    wrong_period   {Expected 100 MHz FCLK0*}
    empty_period   {Expected 100 MHz FCLK0*}
    no_registers   {FCLK0 clocks 0 of 0*}
    unclocked      {FCLK0 clocks 1 of 2*}
    empty_max      {No constrained FCLK0 setup path*}
    empty_min      {No constrained FCLK0 hold path*}
    worst_max      {Invalid or negative FCLK0 setup slack*}
    worst_min      {Invalid or negative FCLK0 hold slack*}
    missing_slack  {Invalid or negative FCLK0 setup slack*}
    infinite       {Invalid or negative FCLK0 setup slack*}
    not_numeric    {Invalid or negative FCLK0 setup slack*}
    global_max     {Negative setup slack*}
    global_min     {Negative hold slack*}
} {
    set calls {}
    if {![catch {source $source_path} message] || ![string match $reason $message] ||
        [lsearch -glob $calls {write_hw_platform *}] != -1} {
        error "Expected build to stop at $fail, got: $message"
    }
    if {$fail eq "synth_1" && [lsearch -glob $calls {launch_runs impl_1 *}] != -1} {
        error "Implementation started after synthesis failed"
    }
}
foreach argv [list {bad} {build 500000 1} {build 100000 3} [list build 400000 2 [pwd]]] {
    set calls {}
    if {![catch {source $source_path}] || [llength $calls]} {error "Expected input rejection: $argv"}
}
puts "PASS: Tcl inputs, single/dual wiring, FCLK0 coverage, setup/hold and XSA guards"
