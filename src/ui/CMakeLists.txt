SET( SOURCES
    Behaviour/GUI_Animations.c
    Behaviour/GUI_Events.c
    Behaviour/GUI_Navigation.c
    Content/assets/fonts/defaultsmall_1.c
    Content/assets/fonts/defaultsmall_1_extra.c
    Content/assets/fonts/font_1.c
    Content/assets/fonts/largebold_1.c
    Content/assets/fonts/largebold_1_extra.c
    Content/assets/fonts/lv_font_montserrat_14_extra.c
    Content/assets/styles/GUI_GlobalStyles.c
    Content/screens/screen.c
    Content/screens/screen_advanced.c
    Content/screens/screen_settings.c
    Content/screens/screen_widgets.c
    GUI.c
    GUI_Variables.c
    ui_helpers.c
)

add_library( GUI ${SOURCES} )

