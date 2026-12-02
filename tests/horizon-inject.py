from pathlib import Path
import sys
target=Path(sys.argv[1])/'src/game-settlement.cpp'
source=target.read_text()
needle='    // The preview is not a frame-rate test: build the exact same district in'
assert source.count(needle)==1
source=source.replace(needle,Path(sys.argv[2]).read_text()+'\n'+needle)
source='#include <cstdlib>\n'+source
target.write_text(source)
