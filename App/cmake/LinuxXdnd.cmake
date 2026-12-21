# JUCE 7ff644f65d: XdndPosition is in physical root coordinates. Unlike
# Displays::physicalToLogical, JUCE's pointer helper accounts for the global
# application scale that screenPosToLocalPos will subsequently remove.
# Patch only the Linux build tree; never rewrite a nested git submodule.
function(nextstudio_fix_linux_xdnd)
    get_target_property(modules juce_gui_basics INTERFACE_JUCE_MODULE_PATH)
    set(gui "${modules}/juce_gui_basics")
    set(unit "${gui}/juce_gui_basics.cpp")
    set(xdnd "${gui}/native/juce_DragAndDrop_linux.cpp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${unit}" "${xdnd}")
    file(READ "${unit}" original)
    file(READ "${xdnd}" drag)
    string(REPLACE "const auto& displays = Desktop::getInstance().getDisplays();
        const auto logicalPos = displays.physicalToLogical ("
        "const auto logicalPos = detail::ScalingHelpers::convertPhysicalScreenPointToLogical ("
        fixed_drag "${drag}")
    string(REPLACE "#include \"native/juce_DragAndDrop_linux.cpp\"" "${fixed_drag}" fixed_unit "${original}")
    get_target_property(sources juce_gui_basics INTERFACE_SOURCES)
    if(fixed_drag STREQUAL drag OR fixed_unit STREQUAL original OR NOT unit IN_LIST sources)
        message(FATAL_ERROR "JUCE's Xdnd implementation changed. Review LinuxXdnd.cmake and retest scaled file drops.")
    endif()

    set(output "${CMAKE_CURRENT_BINARY_DIR}/linux-xdnd/juce_gui_basics.cpp")
    file(GENERATE OUTPUT "${output}" CONTENT "${fixed_unit}")
    set_source_files_properties("${output}" PROPERTIES INCLUDE_DIRECTORIES "${gui}")
    list(REMOVE_ITEM sources "${unit}")
    set_property(TARGET juce_gui_basics PROPERTY INTERFACE_SOURCES "${sources};${output}")
endfunction()
