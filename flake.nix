{
  description = "M5Stack Cardputer向けの再現可能で安全な開発環境";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs =
    { nixpkgs, ... }:
    let
      supportedSystems = [
        "x86_64-linux"
        "aarch64-linux"
      ];
      forAllSystems = nixpkgs.lib.genAttrs supportedSystems;
    in
    {
      devShells = forAllSystems (
        system:
        let
          pkgs = import nixpkgs { inherit system; };
        in
        {
          default = pkgs.mkShell {
            packages = with pkgs; [
              acl
              actionlint
              arduino-cli.pureGoPkg
              coreutils
              curl
              esptool
              findutils
              git
              go-task
              gnugrep
              jq
              python3
              ripgrep
              shellcheck
              shfmt
              usbutils
              unzip
            ];

            shellHook = ''
              export M5STACK_DEV_SHELL=1
              echo "Cardputer開発環境: task device:detect / task arduino:setup / task checker:build"
            '';
          };
        }
      );
    };
}
