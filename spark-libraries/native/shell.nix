{ pkgs ? import <nixpkgs> {} }:
pkgs.mkShell {
  packages = with pkgs; [
    gcc libx11 libgccjit binutils gnumake gmp mpfr libmpc bison flex texinfo
    curl dpkg patch xz perl python3 file
  ];
  hardeningDisable = [ "all" ];
}
