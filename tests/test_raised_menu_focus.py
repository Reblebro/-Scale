"""The controller's current choice has consistent raised focus on every menu.

These source-level assertions complement native UI hit-testing and controller
smoke tests; they do not replace an actual rendered-frame inspection.
"""
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[1]

def read(path):
    return (ROOT/path).read_text()

class RaisedMenuFocusTests(unittest.TestCase):
    def test_shared_elevated_focus_is_real_draw_code(self):
        game=read("src/game.cpp")
        self.assertIn("void raisedMenuButton(Renderer& r,float x,float y",game)
        self.assertIn("r.rect(x+3*s,y+4*s,w,h",game)
        self.assertIn("r.rect(x,y-3*s,w,h",game)
        self.assertIn("float liftedTextY(bool selected,float s)",game)
        self.assertIn("r.diamond(x+13*s",game)
        self.assertIn("r.line(x+12*s,y+46*s",game)

    def test_focus_is_present_on_every_selectable_panel(self):
        game=read("src/game.cpp")
        world=read("src/world-picker.cpp")
        self.assertIn("const bool selected=i==pauseSelection;",game)
        self.assertIn("row.contains(menuMouseX,menuMouseY)",game)
        self.assertIn("const bool selected=i==graphicsRow;",game)
        self.assertIn("const bool selected=settingsRow==i;",game)
        self.assertIn("const bool selected=i==active;",game)
        self.assertIn("const bool selected=i==recipe;",game)
        self.assertIn("const bool selected=i==picker;",game)
        self.assertIn("const bool selected=row==northShopRow;",game)
        self.assertIn("const bool selected=i==commandWheelIndex;",game)
        self.assertIn("const float lift=chosen?-3*s:0.f;",world)
        self.assertIn("if(chosen)renderer.rect(l.x+23*s",world)
        self.assertIn('renderer.text(l.x+l.w-113*s,top+27*s+lift,"A / ENTER"',world)

    def test_settings_display_values_as_visual_meters(self):
        game=read("src/game.cpp")
        self.assertIn("const std::array<float,9> meter={",game)
        self.assertIn("const float barX=x+w-141*s,barY=top+17*s+lift;",game)
        self.assertIn("97*s*meter[i]",game)
        self.assertIn("float(gyroAimMode)*.5f",game)
        self.assertIn("gyroInspectEnabled?1.f:0.f",game)

    def test_controls_tabs_do_not_overlap_title_or_row_hitboxes(self):
        game=read("src/game.cpp")
        self.assertIn("y+54*s,275*s,30*s",game)
        self.assertIn('renderer.text(x+361*s,y+87*s,"CURRENT INPUT"',game)
        self.assertIn("y+102*s,w-30*s,12*28*s",game)
        self.assertIn("const int first=std::clamp(active-5,0,count-12);",game)
        self.assertIn("const float row=y+(102+(i-first)*28)*s;",game)

    def test_inventory_can_be_browsed_with_gamepad_arrows(self):
        game=read("src/game.cpp")
        header=read("src/game.hpp")
        main=read("src/main.cpp")
        self.assertIn("northShopRow{},inventoryFocus{}",header)
        self.assertIn("if(key==Up)inventoryFocus=std::max(0,inventoryFocus-1);",game)
        self.assertIn("if(key==Down)inventoryFocus=std::min(int(owned.size())-1,inventoryFocus+1);",game)
        self.assertIn("if(key==Left)inventoryFocus=std::max(0,inventoryFocus-16);",game)
        self.assertIn("if(key==Right)inventoryFocus=std::min(int(owned.size())-1,inventoryFocus+16);",game)
        self.assertIn("constexpr int perPage=48;",game)
        self.assertIn("raisedMenuButton(renderer,tile.x,tile.y,tile.w,tile.h,s,selected);",game)
        self.assertIn("controller.axis(0),controller.axis(1)",main)
        self.assertIn("case gamepad::MenuDirection::Up:menuKey(platform::Up);",main)

    def test_two_column_material_palette_starts_on_whole_rows(self):
        game=read("src/game.cpp")
        geometry=read("src/menu-hit-test.hpp")
        self.assertIn("inline int paletteFirst(int selected,int count)",geometry)
        self.assertEqual(game.count("menuui::paletteFirst(picker,int(buildPalette.size()))"),2)
        self.assertNotIn("int(buildPalette.size())-11",game)

    def test_north_armory_clicks_focus_before_spending_resources(self):
        game=read("src/game.cpp")
        self.assertIn("if(chosen==northShopRow)purchaseNorth();",game)
        self.assertIn("else northShopRow=chosen;",game)
        self.assertNotIn("northShopRow=std::clamp(int((mouseY-y-61*s)/(53*s)),0,3);",game)

    def test_crafting_and_material_buttons_are_clickable(self):
        game=read("src/game.cpp")
        geometry=read("src/menu-hit-test.hpp")
        self.assertIn("inline Rect craftRow(int visibleRow,int width,int height)",geometry)
        self.assertIn("inline Rect materialTile(int visibleIndex,int width,int height)",geometry)
        self.assertIn("menuui::craftRow(rowIndex,fieldWidth,fieldHeight)",game)
        self.assertIn("menuui::materialTile(row,fieldWidth,fieldHeight)",game)
        self.assertIn("menuui::craftRow(row,width,height).contains(mouseX,mouseY)",game)
        self.assertIn("menuui::materialTile(index-first,width,height).contains(mouseX,mouseY)",game)
        self.assertIn("if(chosen==recipe)craft();",game)
        self.assertIn("else recipe=chosen;",game)
        self.assertIn("if(index==picker){",game)
        self.assertIn("const int item=buildPalette[std::size_t(index)];",game)
        self.assertIn("constructionMode=homestead::buildingMaterial(item)",game)
        self.assertIn("selectMaterial(item);",game)

    def test_mouse_wheel_scrolls_open_menus_not_world(self):
        main=read("src/main.cpp")
        game=read("src/game.cpp")
        self.assertIn("game && game->navigating() &&",main)
        self.assertIn("!game->commandWheelOpen() && !game->inspectingObject()",main)
        self.assertIn("menu_frame_input::wheelSteps(menuWheelCarry,amount)",main)
        self.assertIn("if(steps)game->menuScroll(steps);",main)
        self.assertIn("else if(inventory){",game)
        self.assertIn("inventoryFocus=std::clamp(inventoryFocus-steps*3",game)
        self.assertIn("else if(crafting){",game)
        self.assertIn("key(steps>0?platform::Up:platform::Down);",game)
        self.assertIn("else if(materials){",game)
        self.assertIn("picker=std::clamp(picker-steps*2",game)
        self.assertIn("else if(northTerminal){",game)
        self.assertIn("northShopRow=std::clamp(northShopRow-steps,0,9);",game)
        self.assertIn("northShopRow=std::min(9,northShopRow+1);",game)

    def test_inventory_selection_is_actionable_and_mouse_matches_focus(self):
        game=read("src/game.cpp")
        menu=read("src/menu-hit-test.hpp")
        self.assertIn("if(key==Enter || key==Space){",game)
        self.assertIn("selectMaterial(id);",game)
        self.assertIn('message("This item is stored but cannot be placed");',game)
        self.assertIn("const auto tile=menuui::inventoryTile(offset,width,height);",game)
        self.assertIn("const auto tile=menuui::inventoryTile(offset,int(width),int(height));",game)
        self.assertIn("if(inventoryFocus==index)key(platform::Enter);",game)
        self.assertIn("inline Rect inventoryTile(int slot,int width,int height)",menu)

    def test_mouse_settings_clicks_only_change_values_using_arrow_hitboxes(self):
        game=read("src/game.cpp")
        self.assertIn("settingsRow=action;",game)
        self.assertIn('renderer.text(x+w-218*s,top+9*s+lift,"<"',game)
        self.assertIn('renderer.text(x+w-35*s,top+9*s+lift,">"',game)
        self.assertIn("mouseX>=x+(w-232*s)",game)
        self.assertIn("mouseX>=x+(w-44*s)",game)
        self.assertNotIn("mouseX<x+w/2?platform::Left:platform::Right",game)

    def test_disconnected_gamepad_cannot_enter_capture_by_click(self):
        game=read("src/game.cpp")
        self.assertIn('else message("Connect a controller to remap");',game)
        self.assertIn('if(gamepadConnected)gamepadBindingCapture=true;',game)

    def test_painter_does_not_move_mouse_hitboxes(self):
        game=read("src/game.cpp")
        world=read("src/world-picker.cpp")
        menu=read("src/menu-hit-test.hpp")
        self.assertIn("menuui::pauseRow(i,width,height,!worldTitle.empty())",game)
        self.assertIn("menuui::hitPause(mouseX,mouseY,width,height",game)
        self.assertIn("inline Rect pauseRow(int row,int width,int height,bool hasWorld)",menu)
        self.assertIn("const float lift=chosen?-3*s:0.f;",world)
        self.assertIn("return {x+17*s,y+(52+35*row)*s,w-34*s,35*s};",menu)

if __name__=="__main__":
    unittest.main()
