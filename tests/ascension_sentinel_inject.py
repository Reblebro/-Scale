#!/usr/bin/env python3
"""Instrument a DISPOSABLE checkout only, using the actual Game member and damage implementation.

This is a direct-call native invariant probe, not coverage of every damage source.
It intentionally fails Terra and fails closed if the worker changes the interface.
Never package or publish the instrumented executable.
"""
from pathlib import Path
import argparse

PROBE = r'''
    // Independent Sentinel probe. No damage algorithm is copied.
    witness.active=true;
    unsigned state=0x8badf00du;
    for(unsigned event=0;event<1000000u;++event){
        state^=state<<13;state^=state>>17;state^=state<<5;
        const int damage=1+static_cast<int>(state%1000u);
        damageWitness(damage);
        if(!witness.active)
            throw std::runtime_error("SENTINEL_MORTALITY event="+std::to_string(event+1));
    }
    std::cout<<"SENTINEL_IMMORTALITY_PASS events=1000000 seed=0x8badf00d\n";
    return;
'''
def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("checkout",type=Path)
    ap.add_argument("--disposable",action="store_true",required=True)
    args=ap.parse_args()
    p=args.checkout/"src/game.cpp"
    s=p.read_text()
    marker="void Game::verifyHorror(const std::filesystem::path& path){"
    if s.count(marker)!=1 or "SENTINEL_MORTALITY" in s:
        raise SystemExit("Unsupported or already instrumented Game interface")
    p.write_text(s.replace(marker,marker+PROBE,1))
if __name__=="__main__":
    main()
