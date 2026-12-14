#!/bin/sh
set -eu

project_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir="$project_dir/build/release"
stage_dir="$build_dir/stage"
dist_dir="${1:-$project_dir/dist}"
mkdir -p "$dist_dir"
dist_dir=$(CDPATH= cd -- "$dist_dir" && pwd)
export COPYFILE_DISABLE=1

cmake -S "$project_dir" -B "$build_dir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build "$build_dir" --parallel
ctest --test-dir "$build_dir" --output-on-failure

openssl_include=$(sed -n 's/^OPENSSL_INCLUDE_DIR:PATH=//p' "$build_dir/CMakeCache.txt")
openssl_license="${2:-$openssl_include/../LICENSE.txt}"
if [ ! -f "$openssl_license" ]; then
  printf '%s\n' 'Pass the linked OpenSSL license as the second argument.' >&2
  exit 1
fi

cmake -E remove_directory "$stage_dir"
cmake -E make_directory "$stage_dir/plugin/XPlaneTogether" "$stage_dir/tester/XPlaneTogether-NetworkTester"
cmake -E copy_directory "$build_dir/package/XPlaneTogether" "$stage_dir/plugin/XPlaneTogether"
cmake -E copy_directory "$project_dir/resources/csl" "$stage_dir/plugin/XPlaneTogether/Resources/CSL"
cmake -E copy "$project_dir/README.md" "$project_dir/INSTALLATION.md" "$project_dir/AIRCRAFT_COMPATIBILITY.md" "$project_dir/KNOWN_ISSUES.md" "$stage_dir/plugin/XPlaneTogether/"
for bundle in "$stage_dir/plugin/XPlaneTogether" "$stage_dir/tester/XPlaneTogether-NetworkTester"; do
  cmake -E make_directory "$bundle/Licenses"
  cmake -E copy "$project_dir/THIRD_PARTY_NOTICES.md" "$project_dir/NETWORK_TROUBLESHOOTING.md" "$project_dir/TEST_RESULTS.md" "$bundle/"
  cmake -E copy "$openssl_license" "$bundle/Licenses/OpenSSL-LICENSE.txt"
  cmake -E copy "$project_dir/dependencies/libdatachannel/LICENSE" "$bundle/Licenses/libdatachannel-LICENSE"
  cmake -E copy "$project_dir/dependencies/libdatachannel/deps/libjuice/LICENSE" "$bundle/Licenses/libjuice-LICENSE"
  cmake -E copy "$project_dir/dependencies/libdatachannel/deps/usrsctp/LICENSE.md" "$bundle/Licenses/usrsctp-LICENSE.md"
  cmake -E copy "$project_dir/dependencies/libdatachannel/deps/plog/LICENSE" "$bundle/Licenses/plog-LICENSE"
done
cmake -E copy "$project_dir/dependencies/XPMP2/LICENSE" "$stage_dir/plugin/XPlaneTogether/Licenses/XPMP2-LICENSE"
cmake -E copy "$project_dir/dependencies/xpsdk/license.txt" "$stage_dir/plugin/XPlaneTogether/Licenses/XPlaneSDK-license.txt"
cmake -E copy "$build_dir/XPlaneTogether-NetworkTester" "$stage_dir/tester/XPlaneTogether-NetworkTester/"
cmake -E make_directory "$dist_dir"
cmake -E rm -f "$dist_dir/XPlaneTogether-macOS.zip" "$dist_dir/XPlaneTogether-NetworkTester-macOS.zip"
(cd "$stage_dir/plugin" && /usr/bin/zip -X -q -r "$dist_dir/XPlaneTogether-macOS.zip" XPlaneTogether)
(cd "$stage_dir/tester" && /usr/bin/zip -X -q -r "$dist_dir/XPlaneTogether-NetworkTester-macOS.zip" XPlaneTogether-NetworkTester)
