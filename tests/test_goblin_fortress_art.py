"""Fortress art must match the supported physical fortress blueprints.

Structural C++ smoke checks verify real terrain cells and clearance. These
source contracts catch ornamental geometry regressing to a shared, misaligned
gate facade or floating roof decoration.
"""
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[1]

class FortressArtTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.art=(ROOT/"src/game-settlement.cpp").read_text()
        cls.header=(ROOT/"src/game.hpp").read_text()
        cls.structure=(ROOT/"src/settlement.hpp").read_text()
        cls.generator=(ROOT/"src/settlement.cpp").read_text()

    def test_finest_tier_only_renders_ornament_overlay(self):
        self.assertIn("settlement::showFineFortressTrim(zoom,precision)",self.art)
        self.assertIn("return precision==FineDepth && zoom>=FineDepth-0.5;",self.structure)

    def test_city_buildings_have_shared_architecture_and_clan_signs(self):
        self.assertIn('Fortress::cityHouses',self.art)
        self.assertIn('return cityHouseMaterial(house,x,y,z);',self.structure)
        self.assertIn('for(const auto& house:settlement::Fortress::cityHouses)',self.art)
        self.assertIn('citadel.box({cx-.62,4.76,z-.09}',self.art)
        self.assertIn('if(house.forge){',self.art)

    def test_stall_roofs_persist_as_supported_reusable_city_art(self):
        self.assertIn('Fortress::cityStalls',self.art)
        self.assertIn('return cityStallMaterial(stall,x,y,z);',self.structure)
        self.assertIn('for(const auto& stall:settlement::Fortress::cityStalls)',self.art)
        self.assertIn('stone.box({sx-.18,5.05,sz-.21}',self.art)
        self.assertIn('stone.quad({x,5.08,frontZ}',self.art)

    def test_nearest_clan_road_partner_is_built_before_distant_sites(self):
        self.assertIn('territoryOrder=settlement::Territories::constructionOrder(',self.art)
        self.assertIn('static std::array<int,VillageCount> constructionOrder(Vec viewer,',self.structure)
        self.assertIn('if(sites[0]!=capital && sites[1]!=capital)',self.structure)

    def test_sparse_construction_budgets_writes_and_air_scans_separately(self):
        self.assertIn('struct ConstructionBudget {',self.structure)
        self.assertIn('maxScanned(maxEdits*4)',self.structure)
        self.assertIn('ConstructionBudget budget(maxCells);',self.generator)
        self.assertIn('while(cursor<total && budget.hasCapacity())',self.generator)
        self.assertIn('budget.visit(needed);',self.generator)

    def test_foundations_resume_within_the_real_edit_budget(self):
        # Legacy footing() could make 96 uncounted writes from one cell.
        village=self.generator.split('bool Territories::installVillageSlice(',1)[1].split('bool Territories::installRoadSlice(',1)[0]
        road=self.generator.split('bool Territories::installRoadSlice(',1)[1].split('void Territories::install(',1)[0]
        for builder in (village,road):
            self.assertIn('ConstructionBudget budget(maxCells);',builder)
            self.assertIn('budget.visit(true);',builder)
            self.assertIn('while(cursor<total && budget.hasCapacity())',builder)
            self.assertNotIn('footing(world,',builder)
        self.assertIn('constexpr std::size_t phases=98;',village)
        self.assertIn('constexpr std::size_t phases=200;',road)
        self.assertIn('cursor=sample*phases+96;',road)
        self.assertIn('cursor=sample*phases+196;',road)

    def test_city_patrol_goals_respect_new_building_collisions(self):
        self.assertIn('static bool walkableCityCell(int x,int z)',self.structure)
        self.assertIn('static Vec patrolTarget(Vec requested,Vec anchor)',self.structure)
        self.assertIn('const bool sourceInside=inside(f),goalInside=inside(t);',self.structure)
        self.assertIn('return point(outsideDoor.x,1,outsideDoor.z,seed);',self.structure)
        self.assertIn('settlement::Territories::patrolTarget(',self.art)
        self.assertIn('const bool guildWalk=',self.structure)
        self.assertIn('const bool forgeWalk=',self.structure)

    def test_bastions_are_real_rooms_with_supported_doorway_art(self):
        self.assertIn('static constexpr bool bastionDoor(int x,int z)',self.structure)
        self.assertIn('if(y>=1 && y<=3 && bastionDoor(x,z))return Air;',self.structure)
        self.assertIn('const auto bastionCap=',self.art)
        self.assertIn('bastionCap({9.88,4.04,3.53}',self.art)
        self.assertIn('bastionCap({36.53+eastShift,4.04,23.84+northShift}',self.art)

    def test_outpost_towers_and_guardhouse_have_actual_access(self):
        self.assertIn('if(y<=3 && dz==0 && ((cx==5 && x==cx+3)',self.structure)
        self.assertIn('if(z==3 && x>=17 && x<=18 && y<=5)return Air;',self.structure)
        self.assertIn('for(double x:{8.,15.})',self.art)
        self.assertIn('hut.box({16.80,4.08,2.77}',self.art)
        self.assertIn('if(x==18 && z==4)continue;',self.art)
        self.assertIn('lanternart::post(hut,torch,{10,1,19.5}',self.art)
        self.assertNotIn('lanternart::post(hut,torch,{8,1,z}',self.art)

    def test_enlarged_city_and_outpost_geometry_tracks_physical_roofs(self):
        self.assertIn('width=56,depth=50,height=23',self.structure)
        self.assertIn('outpostWidth=24,outpostDepth=23,outpostHeight=18',self.structure)
        self.assertIn('if(y==14)return Stone;',self.structure)
        self.assertIn('if(y==16)return Stone;',self.structure)
        self.assertIn('if(y==9)return Timber; // complete attic ceiling',self.structure)
        self.assertIn('stone.box({x-.24,9.08,z-.24}',self.art)
        self.assertIn('hut.box({14.05,10.14,double(z)}',self.art)
        self.assertIn('stone.box({double(x),double(y)+.03,z}',self.art)

    def test_ready_roads_share_build_budget_in_every_batch(self):
        begin=self.art.index('void Game::updateMicroDistrict()')
        end=self.art.index('void Game::updateGoblin(',begin)
        update=self.art[begin:end]
        self.assertIn('for(int batch=0;batch<10;batch++)',update)
        self.assertNotIn('if(batch==0)',update)
        self.assertIn('villageCells=4;',update)
        self.assertIn('territoryRoadCursors[road],4);',update)

    def test_city_ramparts_recede_from_inhabited_quarter(self):
        self.assertIn('width=56,depth=50,height=23',self.structure)
        self.assertIn('const bool northAvenue=x>=17 && x<=22 && z>=19;',self.structure)
        self.assertIn('const bool eastPromenade=x>=19 && x<=width-3',self.structure)
        self.assertIn('const int east=width-5,north=depth-5;',self.structure)
        self.assertIn('const double northFacadeZ=double(settlement::Fortress::depth)-.72;',self.art)
        self.assertIn('const double northBanner=double(settlement::Fortress::depth)-.49;',self.art)
        self.assertIn('const double eastShift=settlement::Fortress::width-40.;',self.art)

    def test_outpost_gate_facing_has_distinct_rendered_meshes(self):
        self.assertIn("std::array<Mesh,2> hamletTrim,hamletFlames;",self.header)
        self.assertIn("for(int variant=0;variant<2;++variant)",self.art)
        self.assertIn("const bool east=variant==0;",self.art)
        self.assertIn("const int variant=std::clamp(district-1,0,1);",self.art)
        self.assertIn("hamletTrim[variant].upload(art);",self.art)
        self.assertIn("hamletFlames[variant].upload(flames);",self.art)
        self.assertIn("const Mesh& ornament=capital?fortressTrim:hamletTrim[variant];",self.art)
        self.assertIn("const Mesh* masonry=&sharedCityMasonry[skin];",self.art)
        self.assertNotIn("capital?fortressTrim:hamletTrim,",self.art)

    def test_gate_decoration_is_above_real_walkway(self):
        self.assertIn("const double h1=4.95+1.20*std::sin(a);",self.art)
        self.assertIn("const double h2=4.95+1.20*std::sin(b);",self.art)
        self.assertIn("art.tube({23.22,h1,v1},{23.22,h2,v2}",self.art)
        self.assertIn("art.tube({v1,h1,-.20},{v2,h2,-.20}",self.art)
        self.assertIn("if(gate && y<=6)return Air;",self.structure)
        self.assertIn("if(y<=7)return Air;",self.structure)

    def test_keep_roof_follows_physical_steps(self):
        self.assertIn("const double top=17.10+layer;",self.art)
        self.assertIn("for(int layer=0;layer<3;++layer)",self.art)
        self.assertIn("const int front=layer==2?13:10+layer;",self.art)
        self.assertIn("stone.tube({31.0,19.44,17.},{31.0,22.2,17.}",self.art)
        self.assertNotIn("12.35+.6*(1.-std::abs(x-30.5)/5.)",self.art)

    def test_nordic_gables_have_attached_trusses(self):
        # Sloped roof meshes must be joined to physical attic roof courses.
        self.assertIn('stone.quad({roofLeft,roofLow,frontZ}',self.art)
        self.assertIn('stone.quad({roofPeak,roofHigh,frontZ}',self.art)
        self.assertIn('stone.tube({roofPeak,roofHigh,frontZ}',self.art)
        self.assertIn('hut.quad({ox,11.50,roofFront}',self.art)
        self.assertIn('hut.quad({ridge,15.60,roofFront}',self.art)
        self.assertIn('hut.tube({ridge,15.60,roofFront}',self.art)
        self.assertIn('feet=settlement::Fortress::point(18,23,4,*world.seed);',self.art)

    def test_four_factions_have_reused_distinct_clan_heraldry(self):
        self.assertIn("std::array<Mesh,settlement::Territories::Factions> citadelHeraldry,outpostHeraldry;",self.header)
        self.assertIn("for(int faction=0;faction<settlement::Territories::Factions;++faction)",self.art)
        self.assertIn("citadelHeraldry[std::size_t(faction)].upload(citadel);",self.art)
        self.assertIn("outpostHeraldry[std::size_t(faction)].upload(outpost);",self.art)
        self.assertIn("const int faction=settlement::Territories::faction(activeGoblinVillage);",self.art)
        self.assertIn("renderer.draw(capital?citadelHeraldry[std::size_t(faction)]:",self.art)

    def test_watchtower_details_have_attached_supports(self):
        self.assertIn("for(double cx:{5.,18.})",self.art)
        self.assertIn("art.box({cx-2.88,9.82,dz-.19}",self.art)
        self.assertIn("art.tube({cx+dx,10.17,dz},{cx+dx,11.47,dz}",self.art)
        self.assertIn("lanternart::post(art,flames",self.art)

if __name__=="__main__":
    unittest.main()
