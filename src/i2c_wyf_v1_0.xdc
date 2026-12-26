# Board-specific template, deliberately excluded from the IP file sets.
# Replace the placeholders with pins and I/O standards for your actual
# board/bank, and adapt the names to the external ports in your BD wrapper.
# Both pins must be bidirectional and have external pull-ups.
#
# set_property -dict {PACKAGE_PIN <pin> IOSTANDARD <standard>} [get_ports scl]
# set_property -dict {PACKAGE_PIN <pin> IOSTANDARD <standard>} [get_ports sda]
#
# Constrain the input clock in the board design. No fabric-generated clock
# is needed. Probe state, data_rd or the I/O buffer inputs with a local ILA.
