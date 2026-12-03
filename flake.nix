# FILENAME: flake.nix
{
  description = "theta-utils: Shared <theta/arch.hpp> capability traits, Nix/CMake build helpers, linters, and health checks";

  inputs = {
    nixpkgs.url = "github:nixos/nixpkgs";
    flake-utils.url = "github:numtide/flake-utils";

    treefmt-nix.url = "github:numtide/treefmt-nix";
    treefmt-nix.inputs.nixpkgs.follows = "nixpkgs";
  };

  outputs =
    {
      self,
      nixpkgs,
      flake-utils,
      treefmt-nix,
    }:
    flake-utils.lib.eachDefaultSystem (
      system:
      let
        pkgs = import nixpkgs {
          inherit system;
          config.allowUnfree = true;
        };

        devTools = import ./nix/devTools.nix { inherit pkgs; };

        theta-utils-drv = pkgs.callPackage ./package.nix {
          src = self;
          cmakeOnly = false;
        };

        theta-cmake-drv = pkgs.callPackage ./package.nix {
          src = self;
          cmakeOnly = true;
        };

        test-drv = theta-utils-drv.overrideAttrs (oldAttrs: {
          cmakeBuildType = "Debug";
          doCheck = true;
          THETA_GCC_CXX_FOR_TEST = "${pkgs.gcc}/bin/g++";
          nativeBuildInputs = (oldAttrs.nativeBuildInputs or [ ]) ++ [
            pkgs.llvmPackages_23.clang-tools
            pkgs.python3
          ];
        });

        treefmtEval = treefmt-nix.lib.evalModule pkgs ./treefmt.nix;
      in
      {
        packages = {
          theta-utils = theta-utils-drv;
          cmake = theta-cmake-drv;
          test = test-drv;
          default = theta-utils-drv;
        };

        devShells.default = theta-utils-drv.overrideAttrs (oldAttrs: {
          cmakeBuildType = "Debug";
          doCheck = true;
          THETA_GCC_CXX_FOR_TEST = "${pkgs.gcc}/bin/g++";
          nativeBuildInputs =
            (oldAttrs.nativeBuildInputs or [ ])
            ++ devTools.devShellPackages
            ++ [
              treefmtEval.config.build.wrapper
            ];
        });

        formatter = treefmtEval.config.build.wrapper;

        checks = {
          formatting = treefmtEval.config.build.check self;
          test = test-drv;
        };
      }
    )
    // {
      lib = {
        mkThetaFlake = import ./nix/mkThetaFlake.nix {
          inherit nixpkgs flake-utils treefmt-nix;
          theta-utils-self = self;
        };
        cmakeDir = "${self}/cmake";
        clangFormatConfig = "${self}/.clang-format";
        clangTidyConfig = "${self}/.clang-tidy";
      };
    };
}
