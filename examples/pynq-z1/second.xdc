# Optional second, independent 3.3 V bus. See i2c.xdc for prerequisites.
# PYNQ-Z1 Arduino D10 and D11. Remove any shield that already drives them.
set_property -dict {PACKAGE_PIN T16 IOSTANDARD LVCMOS33} [get_ports {scl_1}]
set_property -dict {PACKAGE_PIN R17 IOSTANDARD LVCMOS33} [get_ports {sda_1}]
