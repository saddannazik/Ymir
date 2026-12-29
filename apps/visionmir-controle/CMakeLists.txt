# Visionmir: small console program that records every button, axis and hat of a controller and writes a report
# (controle-relatorio.txt) to help map controllers. Built next to the emulator's exe by compilar.ps1.
add_executable(visionmir-controle
    src/main.cpp
)
set_target_properties(visionmir-controle PROPERTIES
    OUTPUT_NAME controle-teste
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/apps/ymir-sdl3"
)
target_link_libraries(visionmir-controle PRIVATE
    SDL3::SDL3
)
