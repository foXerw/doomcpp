add_executable(doomcpp_tests
    test_main.cpp
    test_frame.cpp
    test_smoke.cpp
    test_i_system.cpp
    test_m_fixed.cpp
    test_m_tables.cpp
    test_m_random.cpp
    test_wadfile.cpp
    test_p_setup.cpp
    test_p_maputl.cpp
    test_p_map.cpp
    test_p_mobj.cpp
    test_p_tick.cpp
    test_p_attack.cpp
    test_p_enemy.cpp
    test_g_game.cpp
    test_g_save.cpp
    test_sfx.cpp
    test_midi.cpp
    test_p_pspr.cpp
    test_p_spec.cpp
    test_r_draw.cpp
    test_r_data.cpp
    test_r_plane.cpp
    test_r_raster.cpp
    test_r_view.cpp
    test_r_things.cpp
    test_info.cpp
    test_f_title.cpp
)
target_link_libraries(doomcpp_tests PRIVATE doctest doomcore)
target_include_directories(doomcpp_tests PRIVATE ${doctest_SOURCE_DIR}/doctest)

include(doctest)
doctest_discover_tests(doomcpp_tests)
