# FILENAME: nix/devTools.nix
{ pkgs }:
let
  llvmTools = [
    pkgs.llvmPackages_23.bintools
    pkgs.llvmPackages_23.llvm
  ];

  devShellPackages =
    llvmTools
    ++ [
      pkgs.ninja
      pkgs.pkg-config
      pkgs.llvmPackages_23.clang-tools
      pkgs.cmake-format
      pkgs.nixfmt
      pkgs.statix
      pkgs.deadnix
      pkgs.shellcheck
      pkgs.shfmt
      pkgs.ruff
    ]
    ++ pkgs.lib.optionals pkgs.stdenv.hostPlatform.isLinux [
      pkgs.gdb
      pkgs.perf
    ];
in
{
  inherit llvmTools devShellPackages;
}
