# Usage with Vitis IDE:
# In Vitis IDE create a Single Application Debug launch configuration,
# change the debug type to 'Attach to running target' and provide this 
# tcl script in 'Execute Script' option.
# Path of this script: /home/phanikar/BITS/3-2/Projects/Systolic-Array/Vitis_HAR/systolic_array_har_app_system/_ide/scripts/systemdebugger_systolic_array_har_app_system_standalone.tcl
# 
# 
# Usage with xsct:
# To debug using xsct, launch xsct and run below command
# source /home/phanikar/BITS/3-2/Projects/Systolic-Array/Vitis_HAR/systolic_array_har_app_system/_ide/scripts/systemdebugger_systolic_array_har_app_system_standalone.tcl
# 
connect -url tcp:127.0.0.1:3121
targets -set -nocase -filter {name =~"APU*"}
rst -system
after 3000
targets -set -filter {jtag_cable_name =~ "Digilent Zed 210248BB3B59" && level==0 && jtag_device_ctx=="jsn-Zed-210248BB3B59-23727093-0"}
fpga -file /home/phanikar/BITS/3-2/Projects/Systolic-Array/Vitis_HAR/systolic_array_har_app/_ide/bitstream/system_wrapper_hw.bit
targets -set -nocase -filter {name =~"APU*"}
loadhw -hw /home/phanikar/BITS/3-2/Projects/Systolic-Array/Vitis_HAR/systolic_array_har/export/systolic_array_har/hw/system_wrapper_hw.xsa -mem-ranges [list {0x40000000 0xbfffffff}] -regs
configparams force-mem-access 1
targets -set -nocase -filter {name =~"APU*"}
source /home/phanikar/BITS/3-2/Projects/Systolic-Array/Vitis_HAR/systolic_array_har_app/_ide/psinit/ps7_init.tcl
ps7_init
ps7_post_config
targets -set -nocase -filter {name =~ "*A9*#0"}
dow /home/phanikar/BITS/3-2/Projects/Systolic-Array/Vitis_HAR/systolic_array_har_app/Debug/systolic_array_har_app.elf
configparams force-mem-access 0
bpadd -addr &main
