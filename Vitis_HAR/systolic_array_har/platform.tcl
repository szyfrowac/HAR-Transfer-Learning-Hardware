# 
# Usage: To re-create this platform project launch xsct with below options.
# xsct /home/phanikar/BITS/3-2/Projects/Systolic-Array/Vitis_HAR/systolic_array_har/platform.tcl
# 
# OR launch xsct and run below command.
# source /home/phanikar/BITS/3-2/Projects/Systolic-Array/Vitis_HAR/systolic_array_har/platform.tcl
# 
# To create the platform in a different location, modify the -out option of "platform create" command.
# -out option specifies the output directory of the platform project.

platform create -name {systolic_array_har}\
-hw {/home/phanikar/BITS/3-2/Projects/Systolic-Array/vivado_projects/gui_proj/system_wrapper_hw.xsa}\
-proc {ps7_cortexa9_0} -os {standalone} -out {/home/phanikar/BITS/3-2/Projects/Systolic-Array/Vitis_HAR}

platform write
platform generate -domains 
platform active {systolic_array_har}
platform generate
platform generate
