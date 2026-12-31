foreach(lang IN ITEMS cpp ts)
    execute_process(COMMAND "${SIMULATOR}" --legacy --size 1 --seed 1 --first blue
                    --blue-script "ice-template-${lang}.advm"
                    OUTPUT_VARIABLE report_${lang} COMMAND_ERROR_IS_FATAL ANY)
endforeach()
if(NOT report_cpp MATCHES "使用「寒冰箭」" OR NOT report_cpp STREQUAL report_ts)
    message(FATAL_ERROR "Ice template battle reports differ or lack a frost bolt")
endif()
