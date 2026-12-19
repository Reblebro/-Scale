"""Portable horror-redesign checks for the creature officially named `"god."`.

Compiles and runs the pure C++ geometry/animation smoke without SDL, then
guards the identity, gameplay and renderer-safety contracts in source.
"""
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]


class GodHorrorTests(unittest.TestCase):
    def test_portable_geometry_identity_and_motion(self):
        with tempfile.TemporaryDirectory(prefix='scale-god-horror-') as tmp:
            binary = pathlib.Path(tmp) / 'god-horror-smoke'
            subprocess.run(
                ['g++', '-std=c++20', '-O1', '-ffunction-sections', '-fdata-sections',
                 '-Wall', '-Wextra', '-Wpedantic', '-I', str(ROOT / 'src'),
                 str(ROOT / 'tests/god-horror-smoke.cpp'),
                 str(ROOT / 'src/atmosphere.cpp'), str(ROOT / 'src/render.cpp'),
                 str(ROOT / 'src/contact-rig.cpp'),
                 '-Wl,--gc-sections', '-o', str(binary)],
                check=True, capture_output=True, text=True, timeout=90)
            output = subprocess.run([str(binary)], check=True, capture_output=True,
                                    text=True, timeout=25)
            self.assertIn('PASS god identity', output.stdout)
            self.assertIn('deeper asymmetric sockets', output.stdout)
            self.assertIn('stillness damping', output.stdout)

    def test_identity_health_and_legacy_symbols_preserved(self):
        identity = (ROOT / 'src/god-identity.hpp').read_text()
        self.assertIn('inline constexpr std::string_view OfficialName = "\\"god.\\"";', identity)
        self.assertIn('inline constexpr std::string_view LegacySaveId = "witness";', identity)
        game = (ROOT / 'src/game.hpp').read_text()
        self.assertIn('WitnessMaxHealth=1800', game)
        server = (ROOT / 'src/game.cpp').read_text()
        self.assertIn('out<<"witnesshpv2 "', server)
        self.assertIn('py(103),god::OfficialName', (ROOT / 'src/world-picker.cpp').read_text())

    def test_shared_anatomy_and_stillness_are_wired_into_gameplay_and_menu(self):
        expedition = (ROOT / 'src/game-expedition.cpp').read_text()
        picker = (ROOT / 'src/world-picker.cpp').read_text()
        rig = (ROOT / 'src/contact-rig.cpp').read_text()
        for symbol in ('godhorror::cranialCant', 'godhorror::jawHinge',
                       'godhorror::RestGape', 'godhorror::jawGape',
                       'godhorror::headNod', 'godhorror::gazeCatch',
                       'godhorror::lockPulse', 'witness.rig.stillness=godhorror::stillness'):
            self.assertIn(symbol, expedition)
        self.assertNotIn('Vec cranialCant(', expedition)
        for symbol in ('godhorror::cranialCant', 'godhorror::jawHinge',
                       'godhorror::RestShift', 'godhorror::RestGape',
                       'menuRig.stillness=godhorror::stillness'):
            self.assertIn(symbol, picker)
        # The rig must actually use the new field, rather than storing it.
        self.assertIn('std::clamp(stillness,0.,1.)', rig)

    def test_renderer_materials_and_glsl_are_safe_and_specific(self):
        render_h = (ROOT / 'src/render.hpp').read_text()
        render = (ROOT / 'src/render.cpp').read_text()
        self.assertIn('WitnessLidTexture };', render_h)
        for marker in (
            '// "god." skin: sallow, livid, dry parchment',
            'else if(layer==69)',
            '// Wet tarsal margins, receded gums and other torn membranes.',
            'if(layer==69){',
            '// Wet lids and gum tissue: tight highlights from sun, lantern and torch.',
            '// Sick, uneven eyes. Vertex colour holds the mottled iris',
            'cataract bloom, dull veins and yellowed sclera',
            '// Black-brown burial cloth with dry weave, grime and a stained, frayed hem.',
            '// Discoloured enamel: amber plaque near the root',
            'if(layer==39){',
            'if(layer==41){',
        ):
            self.assertIn(marker, render)
        # The new lid material is handled before the atlas fallback and never
        # indexes an out-of-range atlas layer.
        self.assertLess(render.index('else if(layer==69)'),
                        render.index('}else albedo=texture(materials'))
        self.assertIn('gl_FrontFacing', render)
        # No new OpenGL entry points or runtime dependencies were introduced.
        self.assertNotIn('glslang', render)
        self.assertIn('#version 330 core', render)


if __name__ == '__main__':
    unittest.main()
