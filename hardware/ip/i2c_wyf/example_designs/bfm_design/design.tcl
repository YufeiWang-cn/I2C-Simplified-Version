# Source this file in an open Vivado project. Run in a separate simulation
# fileset without touching the project's synthesis sources or default sim_1.
set example_dir [file dirname [file normalize [info script]]]
set rtl_dir [file normalize [file join $example_dir .. .. rtl]]
set sim_name i2c_wyf_bfm
set bench [file join $example_dir i2c_wyf_v2_0_tb.v]
set sources [list $bench]
foreach source_file {divider.v i2c_master.v i2c_burst_top.v top.v
                     axi/i2c_wyf_v2_0_S00_AXI.v axi/i2c_wyf_v2_0.v} {
    lappend sources [file join $rtl_dir $source_file]
}
foreach source_file $sources {
    if {![file isfile $source_file]} {error "Missing simulation input: $source_file"}
}
if {![llength [get_filesets -quiet $sim_name]]} {
    create_fileset -simset $sim_name
}
set sim [get_filesets $sim_name]
set_property source_set {} $sim
set loaded [get_files -quiet -of_objects $sim]
foreach source_file $sources {
    if {[lsearch -exact $loaded $source_file] < 0} {
        add_files -fileset $sim_name -norecurse [list $source_file]
    }
}
set_property file_type SystemVerilog [get_files [list $bench]]
set_property top i2c_wyf_v2_0_tb $sim
set_property xsim.simulate.runtime all $sim
update_compile_order -fileset $sim_name
launch_simulation -simset $sim_name -mode behavioral
