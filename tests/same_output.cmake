# Runs a script in the interpreter and as native code and compares what they print.
execute_process(COMMAND ${VM} --language ${SCRIPT} OUTPUT_VARIABLE a RESULT_VARIABLE ra)
execute_process(COMMAND ${NATIVE} --language ${SCRIPT} OUTPUT_VARIABLE b RESULT_VARIABLE rb)
if(ra OR rb OR a STREQUAL "" OR a MATCHES "ERROR" OR NOT a STREQUAL b)
  message(FATAL_ERROR "Outputs differ.\n--- interpreter ---\n${a}\n--- native ---\n${b}")
endif()
