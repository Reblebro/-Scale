"""Regression contracts for !Scale controller, terrain, forts, North and weapons."""
from pathlib import Path
import unittest
R=Path(__file__).resolve().parents[1]
def get(path):return (R/path).read_text()
class GameplayUpgradeContracts(unittest.TestCase):
    def test_no_playable_pistol(self):
        game=get("src/game.cpp");view=get("src/game-expedition.cpp")
        self.assertIn('if(plan.makes==QuartzSight || plan.makes==PulsePistol)return false;',game)
        self.assertIn("bag[PulsePistol]=0;weapon=PulseRifle;",game)
        self.assertIn("bag[PulseRounds]=12*FullBlock;",game)
        self.assertNotIn("sidearm.upload(",view)
        self.assertNotIn("pulseSidearm",get("src/expedition.cpp"))
        self.assertIn("pulseProjectile(round,flash)",view)
        self.assertNotIn("renderer.draw(rifleEquipped?rifle:sidearm",view)
    def test_boss_survival_and_rifle_upgrades(self):
        header=get("src/game.hpp");game=get("src/game.cpp");shoot=get("src/game-expedition.cpp")
        identity=get("src/god-identity.hpp")
        self.assertNotIn("WitnessMaxHealth",header)
        self.assertIn("LegacyAliveHealth = 1800",identity)
        self.assertIn("god::reactToImpact(witness.active,amount,witness.rage,witnessCaution)",shoot)
        self.assertIn("damageWitness(damage,ray)",shoot)
        self.assertIn("void Game::damageWitness(int amount,Vec direction)",shoot)
        self.assertIn("void damageWitness(int amount,Vec direction={});",header)
        self.assertIn('out<<"witnesshpv2 "',game)
        self.assertIn("magazineCapacity() const{return RifleMagazineCapacity+4*magazineLevel;}",header)
        self.assertIn('out<<"riflemods "',game)
        self.assertIn("const int damage=85+25*damageLevel;",shoot)
        self.assertIn("fireCooldown=autoFireEnabled?0.15:0.0;",shoot)
        self.assertIn("if(autoFireEnabled && armed && controls.fire",game)
    def test_north_home_screen_and_shop(self):
        game=get("src/game.cpp");shoot=get("src/game-expedition.cpp")
        self.assertIn("void Game::purchaseNorth()",game)
        self.assertIn("void Game::drawNorthTerminal(float s)",game)
        self.assertIn("northShopRow=0;northTerminal=true;",game)
        self.assertIn("renderer.draw(northScreen",shoot)
        self.assertIn("bag[PulseRounds]+=12*FullBlock;",game)
        self.assertIn("North rifle upgrades survive reload",game)
    def test_chunk_and_fort_smoothing(self):
        world=get("src/world.cpp");game=get("src/game-settlement.cpp")
        self.assertIn("if(seed && sculptedTerrain){",world)
        self.assertIn("Avoid reading and copying",world)
        self.assertIn("pendingTiles.size()>=3",world)
        self.assertIn("territoryOrder[stage]",game)
        self.assertIn("std::chrono::microseconds(850)",game)
    def test_separate_joystick_setting(self):
        game=get("src/game.cpp");main=get("src/main.cpp")
        self.assertIn('out<<"joysticklook "',game)
        self.assertIn('"Joystick sensitivity"',game)
        self.assertIn("const std::array<float,9> meter={",game)
        self.assertIn("game->look(x*dt*740,y*dt*650,true)",main)
if __name__=="__main__":unittest.main()
