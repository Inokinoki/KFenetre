# Platform-neutral unit tests: plain executables, no Qt required, run via ctest.
function(kfenetre_add_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE ${ARGN})
    kfenetre_target_defaults(${name})
    add_test(NAME ${name} COMMAND ${name})
endfunction()

kfenetre_add_test(test_watchdogpolicy KFenetre::SessionCore)
kfenetre_add_test(test_sessionoptions KFenetre::SessionCore)
kfenetre_add_test(test_appsync KFenetre::AppSyncCore)
kfenetre_add_test(test_watch KFenetre::AppSyncCore)
kfenetre_add_test(test_ctloptions KFenetre::CtlCore)
kfenetre_add_test(test_mode KFenetre::Core)
kfenetre_add_test(test_metakey KFenetre::Core)
kfenetre_add_test(test_windowsbuild KFenetre::Core)

# Windows-only integration tests live in tests/win/ (added from M2).
