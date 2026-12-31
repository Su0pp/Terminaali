{
  description = "Terminaali, a terminal emulator with tabs, split panes and Material 3 Expressive shapes";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs =
    { self, nixpkgs }:
    let
      forAll =
        f:
        nixpkgs.lib.genAttrs [ "x86_64-linux" "aarch64-linux" ] (
          system: f nixpkgs.legacyPackages.${system}
        );
    in
    {
      packages = forAll (pkgs: rec {
        terminaali = pkgs.callPackage ./nix/package.nix { };
        default = terminaali;
      });

      # Builds made with CMake here don't have the places of Qt's parts in them, so the shell says where they are.
      devShells = forAll (
        pkgs:
        let
          inherit (self.packages.${pkgs.stdenv.hostPlatform.system}) terminaali;
        in
        {
          default = pkgs.mkShell {
            inputsFrom = [ terminaali ];
            QT_PLUGIN_PATH = terminaali.plugins;
            NIXPKGS_QT6_QML_IMPORT_PATH = terminaali.modules;
          };
        }
      );

      checks = forAll (pkgs: {
        inherit (self.packages.${pkgs.stdenv.hostPlatform.system}) terminaali;
      });

      formatter = forAll (pkgs: pkgs.nixfmt);
    };
}
