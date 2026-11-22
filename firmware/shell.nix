{ pkgs ? import <nixpkgs> {} } :
let
  # lf = pkgs.callPackage ./nix/lf.nix {};
  # lingo = pkgs.callPackage ./nix/lingo.nix {};
in 
pkgs.mkShell {
  packages = with pkgs; [
    picotool
    cmake
    gcc-arm-embedded
    openocd
    git
    nodejs
    zellij
    screen
    gdb
    #fzf
    # nixpkgs only packages bleak for Linux (it builds against BlueZ).
    # On macOS, bleak is pip-installed into .venv by the shellHook below.
    (python3.withPackages (ps: pkgs.lib.optionals pkgs.stdenv.isLinux [
      ps.bleak
    ]))
  ];
  buildInputs = [
    # lf
    # lingo
  ];

  # TODO: integrate dependencies into nix
  shellHook = ''
    echo "[shell] hook start"
    echo "[shell] setup pico-sdk"
    git submodule update --init
    cd pico-sdk/
    git submodule update --init
    export PICO_SDK_PATH="$PWD"
    cd ../
    echo "[shell] copy robot header"
    echo "[shell] setup testbed"
    cd test/
    npm install
    cd ../
  '' + pkgs.lib.optionalString pkgs.stdenv.isDarwin ''
    echo "[shell] setup python venv with bleak (macOS)"
    if [ ! -d .venv ]; then
      python3 -m venv .venv
    fi
    source .venv/bin/activate
    python3 -c "import bleak" 2>/dev/null || pip install --quiet bleak
  '' + ''
    echo "[shell] hook end"
    '';
}
