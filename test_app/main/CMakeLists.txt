idf_component_register(SRCS "main.c" PRIV_REQUIRES common_ota common_wifi)
target_compile_options(${COMPONENT_LIB} PRIVATE -Werror)
