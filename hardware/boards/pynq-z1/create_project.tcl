# Vivado 2022.2, from the repository root:
# vivado -mode batch -source hardware/boards/pynq-z1/create_project.tcl -tclargs project 100000 1
# Replace project with build for implementation and XSA export.
set board_dir [file normalize [file dirname [info script]]]
set repo [file normalize [file join $board_dir .. .. ..]]
set ip_dir [file join $repo hardware ip i2c_wyf]
set action [lindex $argv 0]
set hz [lindex $argv 1]
set buses [lindex $argv 2]
if {$action eq ""} {set action project}
if {$hz eq ""} {set hz 100000}
if {$buses eq ""} {set buses 1}
if {[llength $argv] > 4 || $action ni {project build} || $buses ni {1 2} ||
    ![regexp {^[1-9][0-9]+$} $hz] || $hz < 1000 || $hz > 400000} {
    error "Usage: -tclargs project|build <1000..400000 Hz> <1|2 buses> ?new-output-folder?"
}
set out [lindex $argv 3]
if {$out eq ""} {set out [file join $repo build pynq_z1_${hz}_${buses}]}
set out [file normalize $out]
if {[file exists $out]} {error "Choose a new output directory. Refusing to overwrite $out"}

# Check the package and constraints before creating any project files.
set required [list [file join $ip_dir component.xml] [file join $board_dir i2c.xdc]]
if {$buses == 2} {lappend required [file join $board_dir second.xdc]}
foreach input $required {
    if {![file isfile $input]} {error "Missing project input: $input"}
}

# Require a board preset: selecting just the device cannot configure the DDR.
set boards [lsort -dictionary [get_board_parts -quiet -regexp -nocase {^[^:]+:pynq[-_]?z1:[^:]+:[^:]+$}]]
if {![llength $boards]} {error "Install the PYNQ-Z1 board files, restart Vivado and retry."}
set board [lindex $boards end]
create_project tof $out -part xc7z020clg400-1
set_property board_part $board [current_project]
set_property target_language Verilog [current_project]
set_property ip_repo_paths [list $ip_dir] [current_project]
update_ip_catalog
if {![llength [get_ipdefs -all -quiet xilinx.com:user:i2c_wyf:2.0]]} {
    error "Cannot find i2c_wyf 2.0 in $ip_dir"
}

create_bd_design design_1
proc connect_pins {args} {
    set pins {}
    foreach pin $args {lappend pins [get_bd_pins $pin]}
    connect_bd_net {*}$pins
}
set ps [create_bd_cell -type ip -vlnv xilinx.com:ip:processing_system7:5.5 processing_system7_0]
apply_bd_automation -rule xilinx.com:bd_rule:processing_system7 \
    -config {make_external "FIXED_IO, DDR" apply_board_preset "1" Master "Disable" Slave "Disable"} $ps
set_property -dict [list CONFIG.PCW_USE_M_AXI_GP0 1 CONFIG.PCW_EN_CLK0_PORT 1 \
    CONFIG.PCW_EN_RST0_PORT 1 CONFIG.PCW_FPGA0_PERIPHERAL_FREQMHZ 100 \
    CONFIG.PCW_UART0_PERIPHERAL_ENABLE 1 CONFIG.PCW_UART0_UART0_IO {MIO 14 .. 15} \
    CONFIG.PCW_USE_FABRIC_INTERRUPT 1 CONFIG.PCW_IRQ_F2P_INTR 1] $ps
set fabric [create_bd_cell -type ip -vlnv xilinx.com:ip:axi_interconnect:2.1 fabric]
set_property -dict [list CONFIG.NUM_SI 1 CONFIG.NUM_MI $buses] $fabric
set reset [create_bd_cell -type ip -vlnv xilinx.com:ip:proc_sys_reset:5.0 reset_0]
set_property CONFIG.C_EXT_RESET_HIGH 0 $reset
set locked [create_bd_cell -type ip -vlnv xilinx.com:ip:xlconstant:1.1 one]
set_property CONFIG.CONST_VAL 1 $locked
connect_pins one/dout reset_0/dcm_locked
connect_pins processing_system7_0/FCLK_RESET0_N reset_0/ext_reset_in
connect_pins reset_0/interconnect_aresetn fabric/ARESETN
connect_bd_intf_net [get_bd_intf_pins processing_system7_0/M_AXI_GP0] [get_bd_intf_pins fabric/S00_AXI]
set clocks [list processing_system7_0/FCLK_CLK0 processing_system7_0/M_AXI_GP0_ACLK \
    fabric/ACLK fabric/S00_ACLK reset_0/slowest_sync_clk]
set resets [list reset_0/peripheral_aresetn fabric/S00_ARESETN]
set concat [create_bd_cell -type ip -vlnv xilinx.com:ip:xlconcat:2.1 irqs]
set_property CONFIG.NUM_PORTS $buses $concat
connect_pins irqs/dout processing_system7_0/IRQ_F2P

for {set i 0} {$i < $buses} {incr i} {
    set name i2c_wyf_$i
    set ip [create_bd_cell -type ip -vlnv xilinx.com:user:i2c_wyf:2.0 $name]
    set_property -dict [list CONFIG.CLK_HZ 100000000 CONFIG.I2C_HZ $hz] $ip
    set mi [format M%02d $i]
    connect_bd_intf_net [get_bd_intf_pins fabric/${mi}_AXI] [get_bd_intf_pins $name/S00_AXI]
    lappend clocks fabric/${mi}_ACLK $name/s00_axi_aclk
    lappend resets fabric/${mi}_ARESETN $name/s00_axi_aresetn
    connect_pins $name/irq irqs/In$i
    set suffix [expr {$i == 0 ? "" : "_1"}]
    foreach pin {scl sda} {
        set port [create_bd_port -dir IO $pin$suffix]
        connect_bd_net $port [get_bd_pins $name/$pin]
    }
    set base [format 0x%08X [expr {0x43C00000 + 0x10000*$i}]]
    assign_bd_address -target_address_space [get_bd_addr_spaces processing_system7_0/Data] \
        -offset $base -range 4K [get_bd_addr_segs $name/S00_AXI/S00_AXI_reg]
}
connect_pins {*}$clocks
connect_pins {*}$resets
validate_bd_design
save_bd_design
set bd [get_files design_1.bd]
generate_target all $bd
add_files -norecurse [make_wrapper -files $bd -top]
set_property top design_1_wrapper [current_fileset]
add_files -fileset constrs_1 -norecurse [file join $board_dir i2c.xdc]
if {$buses == 2} {
    add_files -fileset constrs_1 -norecurse [file join $board_dir second.xdc]
}
update_compile_order -fileset sources_1
if {$action eq "build"} {
    launch_runs synth_1
    wait_on_run synth_1
    if {[get_property PROGRESS [get_runs synth_1]] ne "100%"} {error "Synthesis failed"}
    launch_runs impl_1 -to_step write_bitstream
    wait_on_run impl_1
    if {[get_property PROGRESS [get_runs impl_1]] ne "100%"} {error "Implementation failed"}
    open_run impl_1
    report_io -file [file join $out io.rpt]
    report_clocks -file [file join $out clocks.rpt]
    check_timing -verbose -file [file join $out coverage.rpt]
    report_timing_summary -report_unconstrained -file [file join $out timing.rpt]
    report_drc -file [file join $out drc.rpt]

    # PG082 defines FCLK0 on PS7 pin FCLKCLK[0]. Inspect the implemented
    # clock, independent of the generated instance and clock names.
    set fclk_pin [get_pins -hierarchical -filter {REF_PIN_NAME == "FCLKCLK[0]"}]
    if {[llength $fclk_pin] != 1} {error "Expected one PS7 FCLK0 pin: inspect clocks.rpt"}
    set fclk [get_clocks -of_objects $fclk_pin]
    if {[llength $fclk] != 1} {error "Expected one FCLK0 clock: inspect clocks.rpt"}
    set period [get_property PERIOD $fclk]
    if {![string is double -strict $period] || $period != 10.0} {
        error "Expected 100 MHz FCLK0 (10 ns), got '$period' ns: inspect clocks.rpt"
    }

    # All PL flip-flops in this board design must use FCLK0. Check only
    # 7-series FD* cells, excluding PS hard blocks and asynchronous I/O.
    set total [llength [get_cells -hierarchical -filter {REF_NAME =~ FD*}]]
    set clocked [llength [filter [all_registers -clock $fclk] {REF_NAME =~ FD*}]]
    if {!$total || $clocked != $total} {
        error "FCLK0 clocks $clocked of $total PL flip-flops: inspect coverage.rpt"
    }

    foreach {kind check_name} {max setup min hold} {
        set worst [get_timing_paths -delay_type $kind -from $fclk -to $fclk \
            -no_report_unconstrained -max_paths 1]
        if {[llength $worst] != 1} {
            error "No constrained FCLK0 $check_name path: inspect timing.rpt"
        }
        set slack [get_property SLACK $worst]
        if {![string is double -strict $slack] || !($slack >= 0.0 && $slack < Inf)} {
            error "Invalid or negative FCLK0 $check_name slack '$slack': inspect timing.rpt"
        }
        # Also reject violations outside the FCLK0-to-FCLK0 path group.
        if {[llength [get_timing_paths -delay_type $kind -slack_lesser_than 0 \
                -no_report_unconstrained -max_paths 1]]} {
            error "Negative $check_name slack: inspect timing.rpt"
        }
        puts "FCLK0 $check_name slack: $slack ns"
    }
    write_hw_platform -fixed -include_bit [file join $out tof.xsa]
}
puts "PYNQ-Z1 ($board), $buses bus(es), SCL target $hz Hz: $out"
