# Fails the build if a pthread function is left unresolved. libstdc++ only refers to them weakly, so
# the linker says nothing and the first call jumps to address 0 on the console.
#   cmake -DNM=<nm> -DELF=<eboot> -P check_weak.cmake
execute_process(COMMAND "${NM}" "${ELF}" OUTPUT_VARIABLE symbols RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Can't read ${ELF}")
endif()
string(REGEX MATCHALL "[\n] +w _*pthread[a-z_]*" missing "\n${symbols}")
if(missing)
    message(FATAL_ERROR "Unresolved pthread functions in ${ELF}:${missing}")
endif()
if(NOT symbols MATCHES " sceUserMainThreadStackSize[\r\n]")
    message(FATAL_ERROR "sceUserMainThreadStackSize was dropped from ${ELF}: the main thread would get the default stack")
endif()
