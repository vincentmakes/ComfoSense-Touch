#include "GUI.h"



lv_obj_t* GUI_Screen__screen;
lv_obj_t*  GUI_Panel__screen__panel;
lv_obj_t*   GUI_Label__screen__time;
lv_obj_t*   GUI_Label__screen__date;
lv_obj_t*   GUI_Label__screen__filter;
lv_obj_t*   GUI_Image__screen__image;
lv_obj_t*   GUI_Image__screen__wifi;
lv_obj_t*  GUI_Panel__screen__panel_1;
lv_obj_t*   GUI_Button__screen__BSpeedMinus;
lv_obj_t*    GUI_Image__screen__minus;
lv_obj_t*   GUI_Button__screen__BSpeedPlus;
lv_obj_t*    GUI_Image__screen__plus;
lv_obj_t*   GUI_Button__screen__buttonspeedboost;
lv_obj_t*    GUI_Label__screen__labelboost;
lv_obj_t*  GUI_Label__screen__insideTemp;
lv_obj_t*  GUI_Label__screen__outsideTemp;
lv_obj_t*  GUI_Label__screen__insideHum;
lv_obj_t*  GUI_Label__screen__outsideHum;
lv_obj_t*  GUI_Button__screen__autobutton;  // AUTO / MANUAL mode button
lv_obj_t*   GUI_Label__screen__autolabel;
lv_obj_t*  GUI_Clock__screen__mode;  // clock next to it: a temporary speed, drawn in code
lv_obj_t*  GUI_Image__screen__fanspeed0;
lv_obj_t*  GUI_Image__screen__fanspeed1;
lv_obj_t*  GUI_Image__screen__fanspeed2;
lv_obj_t*  GUI_Image__screen__fanspeed3;
lv_obj_t*  GUI_Image__screen__fanspeedboost;
lv_obj_t*  GUI_Dropdown__screen__modedropdown;
lv_obj_t*  GUI_Button__screen__centerfan;
lv_obj_t*  GUI_Label__screen__boosttimer;  // NEW: Boost timer label

lv_obj_t* GUI_Screen__advanced;              // performance screen

lv_obj_t* GUI_Screen__settings;              // settings screen
lv_obj_t*  GUI_Panel__settings__brightness;
lv_obj_t*   GUI_Slider__settings__brightness;

lv_obj_t* GUI_Screen__network;               // network screen


lv_style_t GUI_Style__class_IjzeXjGNl2hqzr__;
lv_style_t GUI_Style__class_YGYDXpOgt1PZ82__;
lv_style_t GUI_Style__class_Togbz3UaTq5x9x__;
lv_style_t GUI_Style__class_cGz9MAbjN4QZbT__;
lv_style_t GUI_Style__class_x3c54mLQde9cTS__;
lv_style_t GUI_Style__class_2QBFIVRjDIrU4g__;
lv_style_t GUI_Style__class_5up8hpXSh7ZNGY__;
lv_style_t GUI_Style__class_1v6NR7CCKSOY1p__;
lv_style_t GUI_Style__class_ZQFNgZyvWmNGIo__;
lv_style_t GUI_Style__class_qitjx2mC7B2BMR__;
lv_style_t GUI_Style__class_MeHq32ICIpTQi8__;
lv_style_t GUI_Style__class_fP8ERHUGv3DkcB__;
lv_style_t GUI_Style__class_LoaGBPa9UrG7CJ__;
lv_style_t GUI_Style__class_xEEcgMbVy8vNcO__;
lv_style_t GUI_Style__class_bAPqNI9bRId5Fl__;
lv_style_t GUI_Style__class_UtNSkp6cFAlBRt__;
lv_style_t GUI_Style__class_8RAAmaM7qkaMFY__;
lv_style_t GUI_Style__class_i65QyXalE1u3QM__;
lv_style_t GUI_Style__class_5qfkyxJclqQGgq__;
lv_style_t GUI_Style__class_e43nEdwxt3dT0L__;
lv_style_t GUI_Style__class_kr8vNLKWRCqnOJ__;
lv_style_t GUI_Style__class_V1ohqLxZAM4F0a__;