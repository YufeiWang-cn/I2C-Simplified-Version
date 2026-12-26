# PYNQ-Z1 only. Add to the board project, not the packaged IP.
# Arduino digital IO 8/9, NOT the dedicated SCL/SDA positions.
# Use a 3.3 V compatible bus and check the pull-ups before applying power.
# https://github.com/Xilinx/PYNQ/blob/v3.0.1/boards/Pynq-Z1/base/vivado/constraints/base.xdc#L96-L103
set_property -dict {PACKAGE_PIN V17 IOSTANDARD LVCMOS33} [get_ports {scl}]
set_property -dict {PACKAGE_PIN V18 IOSTANDARD LVCMOS33} [get_ports {sda}]
