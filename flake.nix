{
  description = "SSSP Lab: shortest-path visualization and benchmarks";
  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    # Pinned before 3f60392: later AppRuns bind the bundled store to /nix/store/store
    # on hosts without /nix/store, so the AppImage fails there with "cannot exec".
    nix-appimage.url = "github:ralismark/nix-appimage/7946addbc0d97e358a6d7aefe5e82310f0fe6b18";
  };

  outputs =
    { self, nixpkgs, nix-appimage }:
    let
      # Linux only: the backend pins benchmark threads with Linux APIs.
      systems = [
        "x86_64-linux"
        "aarch64-linux"
      ];
      forAllSystems = f: nixpkgs.lib.genAttrs systems (system: f nixpkgs.legacyPackages.${system} system);
      backendPort = 8080;
      frontendPort = 5173;
    in
    {
      packages = forAllSystems (
        pkgs: system:
        let
          # Same sources as the FetchContent declarations in backend/CMakeLists.txt.
          # The Nix sandbox has no network, so CMake gets them as local directories.
          googletest = pkgs.fetchzip {
            url = "https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip";
            hash = "sha256-t0RchAHTJbuI5YW4uyBPykTvcjy90JW9AOPNjIhwh6U=";
          };
          httplib = pkgs.fetchzip {
            url = "https://github.com/yhirose/cpp-httplib/archive/refs/tags/v0.67.0.tar.gz";
            hash = "sha256-YgWBhGsWfwlUrIWQBBkVasHHSG6k9WWyKJ6Nf3UiTik=";
          };
          json = pkgs.fetchzip {
            url = "https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz";
            hash = "sha256-tOInM4YYi/cbHCWP2R0jlFzlaTN0ZVgHFMWagz9Wnvk=";
          };

          backend = pkgs.stdenv.mkDerivation {
            pname = "shortest-path-backend";
            version = "0.1.0";
            src = ./.;

            nativeBuildInputs = [ pkgs.cmake ];
            buildInputs = [ pkgs.boost ];

            cmakeFlags = [
              "-DCMAKE_BUILD_TYPE=Release"
              "-DFETCHCONTENT_FULLY_DISCONNECTED=ON"
              "-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=${googletest}"
              "-DFETCHCONTENT_SOURCE_DIR_HTTPLIB=${httplib}"
              "-DFETCHCONTENT_SOURCE_DIR_JSON=${json}"
            ];

            doCheck = true;

            # CMake has no install rules, so copy the binaries by hand.
            installPhase = ''
              install -Dm755 backend/shortest_path_backend $out/bin/shortest_path_backend
              install -Dm755 backend/backend_tests $out/bin/backend_tests
            '';

            # `nix run .#backend` would otherwise look for bin/<pname>.
            meta.mainProgram = "shortest_path_backend";
          };

          frontend = pkgs.runCommand "shortest-path-frontend" { } ''
            cp -r ${./frontend} $out
          '';

          serveFrontend = pkgs.writeShellScriptBin "sssp-lab-frontend" ''
            exec ${pkgs.python3}/bin/python3 -u -m http.server ${builtins.toString frontendPort} --bind 0.0.0.0 -d ${frontend}
          '';

          processCompose = pkgs.writeText "process-compose.yaml" (
            builtins.toJSON {
              version = "0.5";
              processes = {
                backend.command = "${backend}/bin/shortest_path_backend --port ${builtins.toString backendPort}";
                frontend.command = "${serveFrontend}/bin/sssp-lab-frontend";
              };
            }
          );
        in
        rec {
          inherit backend frontend serveFrontend;

          # process-compose's own API server defaults to port 8080, which the backend uses.
          default = pkgs.writeShellScriptBin "sssp-lab" ''
            exec ${pkgs.process-compose}/bin/process-compose up --no-server --config ${processCompose} "$@"
          '';

          test = pkgs.writeShellScriptBin "sssp-lab-test" ''
            exec ${backend}/bin/backend_tests "$@"
          '';

          appimage = nix-appimage.bundlers.${system}.default default;
        }
      );

      apps = forAllSystems (
        pkgs:
        let
          pkgs' = self.packages.${pkgs.stdenv.hostPlatform.system};
        in
        {
          default = {
            type = "app";
            program = "${pkgs'.default}/bin/sssp-lab";
          };
          test = {
            type = "app";
            program = "${pkgs'.test}/bin/sssp-lab-test";
          };
          # The frontend package is plain static files, so `nix run .#frontend` needs a server.
          frontend = {
            type = "app";
            program = "${pkgs'.serveFrontend}/bin/sssp-lab-frontend";
          };
        }
      );

      devShells = forAllSystems (pkgs: {
        default = pkgs.mkShell {
          inputsFrom = [ self.packages.${pkgs.stdenv.hostPlatform.system}.backend ];
          packages = [
            pkgs.python3
            pkgs.process-compose
          ];
        };
      });
    };
}
