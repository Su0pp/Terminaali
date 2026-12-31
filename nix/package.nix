{
  lib,
  stdenv,
  cmake,
  kdePackages,
  libvterm-neovim,
  ninja,
  pkg-config,
  qt6,
  zlib,
}:

let
  # Where the parts of Qt are that it loads while running. The usual way is a wrapper that puts them in the environment,
  # but everything started in a terminal inherits that, and other Qt programs would then load the wrong plugins.
  qtParts = [
    qt6.qtbase
    qt6.qtdeclarative
    qt6.qtsvg
    qt6.qtwayland
    kdePackages.layer-shell-qt
  ];
  folders = prefix: lib.concatMapStringsSep ":" (part: "${lib.getBin part}/${prefix}") qtParts;
  plugins = folders qt6.qtbase.qtPluginPrefix;
  modules = folders qt6.qtbase.qtQmlPrefix;
in
stdenv.mkDerivation {
  pname = "terminaali";
  # The version is in one place only.
  version = builtins.head (
    builtins.match ".*project\\(terminaali VERSION ([0-9.]+) .*" (builtins.readFile ../CMakeLists.txt)
  );

  src = lib.fileset.toSource {
    root = ../.;
    fileset = lib.fileset.unions [
      ../CMakeLists.txt
      ../LICENSE
      ../data
      ../qml
      ../src
      ../terminaali.desktop
    ];
  };

  strictDeps = true;
  nativeBuildInputs = [
    cmake
    ninja
    pkg-config
  ];
  buildInputs = qtParts ++ [
    libvterm-neovim # what other distributions call libvterm; the libvterm of nixpkgs is something else
    zlib
  ];

  cmakeFlags = [
    (lib.cmakeFeature "TERMINAALI_QT_PLUGINS" plugins)
    (lib.cmakeFeature "TERMINAALI_QML_MODULES" modules)
  ];
  dontWrapQtApps = true;
  passthru = { inherit plugins modules; }; # for the development shell

  doInstallCheck = true;
  installCheckPhase = ''
    runHook preInstallCheck
    $out/bin/terminaali --version | grep -F "terminaali $version"
    runHook postInstallCheck
  '';

  meta = {
    description = "Terminal emulator with tabs, split panes and Material 3 Expressive shapes";
    homepage = "https://github.com/Su0pp/Terminaali";
    license = lib.licenses.gpl3Only;
    platforms = lib.platforms.linux;
    mainProgram = "terminaali";
  };
}
