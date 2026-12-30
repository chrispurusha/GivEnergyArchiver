# Building GivEnergyArchiver

Clone beside SynthLib:

```
git clone --recurse-submodules https://github.com/chrispurusha/SynthLib.git
git clone https://github.com/chrispurusha/GivEnergyArchiver.git
cd GivEnergyArchiver && ./do-build
```

`./do-build` builds a universal Release app and installs it in `/Applications` (`--no-install` builds only; it will
not replace a running copy). Or open `GivEnergyArchiver.xcodeproj` and build; either runs `../SynthLib/do-build`
first. After editing source files, run `./do-uncrustify` (`brew install uncrustify`).
