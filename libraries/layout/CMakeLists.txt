set(NAME "layout")
# DEPENDS_ON: image vec canvas2d fontinfo svg2 window paths

# include(${PROJECT_SOURCE_DIR}/cmake/StaticAnalyzers.cmake)

add_library(${NAME} STATIC
recti.h recti.cpp
sizebound.h sizebound.cpp
layouthelper.h layouthelper.cpp
layoutcore.h layoutcore.cpp
layoutcontainers.h layoutcontainers.cpp
layoutwidgets.h layoutwidgets.cpp
texteditline.h texteditline.cpp
textgeometry.h textgeometry.cpp
texteditbox.h texteditbox.cpp
rectdraw.h rectdraw.cpp
layoutmanager.h layoutmanager.cpp
layoutcontext.h layoutcontext.cpp
layoutcalcs.h layoutcalcs.cpp
layoutmenu.h layoutmenu.cpp
layouttabs.h layouttabs.cpp
layoutflyout.h layoutflyout.cpp
layoutexpander.h layoutexpander.cpp
propertybag.h propertybag.cpp
icondrawer.h icondrawer.cpp
layoutbutton.h layoutbutton.cpp
layoutdraghandle.cpp layoutdraghandle.h
layoutslider.cpp layoutslider.h
layoutscrollbar.cpp layoutscrollbar.h
layoutscroll.cpp layoutscroll.h
layoutadapter.cpp layoutadapter.h
layouttext.cpp layouttext.h
layoutmodalframe.cpp layoutmodalframe.h
layouttooltipanchor.cpp layouttooltipanchor.h
layoutlabel.cpp layoutlabel.h
layoutimage.cpp layoutimage.h
layouttoggle.cpp layouttoggle.h
layoutseparator.cpp layoutseparator.h
windowlayoutcontext.cpp windowlayoutcontext.h
theme.cpp theme.h
skin.cpp skin.h
widgets.cpp widgets.h
settingspanel.cpp settingspanel.h
)

target_link_libraries(${NAME} PUBLIC  image_base mssm_paths mssm_window mssm_vec canvas2d mssm_fontinfo svg2)

# target_link_libraries(${NAME} PUBLIC mssm_array mssm_rand mssm_paths mssm_vec print_compat)

set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

if(MSSM_BUILD_TESTS)
    add_subdirectory(tests)
endif()
