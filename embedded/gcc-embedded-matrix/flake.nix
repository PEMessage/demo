{
  description = "gcc-arm-embedded -mslow-flash-data + -fstack-protector ICE test environment";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-24.05";
    multiverse.url = "github:fzakaria/nixpkgs-multiverse";
  };

  outputs = { self, nixpkgs, multiverse }:
    let
      system = "x86_64-linux";
      pkgs = import nixpkgs { inherit system; };
      mv = multiverse.multiverse.${system};

      cases = [
        { major = "10"; attr = "gcc-arm-embedded-10"; ver = "10.3.1"; }
        { major = "11"; attr = "gcc-arm-embedded-11"; ver = "11.3.rel1"; }
        { major = "12"; attr = "gcc-arm-embedded-12"; ver = "12.3.rel1"; }
        { major = "13"; attr = "gcc-arm-embedded-13"; ver = "13.3.rel1"; }
        { major = "14"; attr = "gcc-arm-embedded-14"; ver = "14.3.rel1"; }
        { major = "15"; attr = "gcc-arm-embedded-15"; ver = "15.3.rel2"; }
      ];
    in
    {
      # Export each toolchain as GCC_<major> because their bin/arm-none-eabi-gcc names collide.
      devShells.${system}.default = pkgs.mkShell {
        shellHook = pkgs.lib.concatMapStrings (c: ''
          export GCC_${c.major}="${(mv.fast.version c.attr c.ver).out}/bin/arm-none-eabi-gcc"
        '') cases;
      };
    };
}
