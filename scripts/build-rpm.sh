#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
default_version="$(sed -n 's/^project(SonaMusic VERSION \([0-9.]*\).*/\1/p' "$project_root/CMakeLists.txt" | head -n1)"
rpm_version="${1:-$default_version}"

if [[ -z "$rpm_version" ]]; then
    echo "Failed to determine project version from $project_root/CMakeLists.txt" >&2
    exit 1
fi

if [[ ! "$rpm_version" =~ ^[0-9]+([.][0-9]+)*$ ]]; then
    echo "RPM version must contain only numeric components, for example: 0.2.0" >&2
    exit 2
fi

for command_name in cmake ninja rpmbuild desktop-file-validate; do
    if ! command -v "$command_name" >/dev/null 2>&1; then
        echo "Required command is missing: $command_name" >&2
        exit 1
    fi
done

desktop_file="$project_root/packaging/sona-music.desktop"
spec_file="$project_root/packaging/sona-music.spec"
icon_file="$project_root/assets/app/sona-music.svg"
qt_src_dir="$project_root"
qt_build_dir="$project_root/build-rpm"
binary_file="$qt_build_dir/sona-music"
output_dir="$project_root/dist"
rpm_topdir="$(mktemp -d)"

cleanup() {
    rm -rf -- "$rpm_topdir"
}
trap cleanup EXIT

desktop-file-validate "$desktop_file"

cmake -S "$qt_src_dir" -B "$qt_build_dir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_SKIP_RPATH=ON -DBUILD_TESTING=OFF
cmake --build "$qt_build_dir"

mkdir -p \
    "$rpm_topdir/BUILD" \
    "$rpm_topdir/BUILDROOT" \
    "$rpm_topdir/RPMS" \
    "$rpm_topdir/SOURCES" \
    "$rpm_topdir/SPECS" \
    "$rpm_topdir/SRPMS"

install -m0755 "$binary_file" "$rpm_topdir/SOURCES/sona-music"
install -m0644 "$desktop_file" "$rpm_topdir/SOURCES/sona-music.desktop"
install -m0644 "$icon_file" "$rpm_topdir/SOURCES/sona-music.svg"
install -m0644 "$project_root/LICENSE" "$rpm_topdir/SOURCES/LICENSE"
install -m0644 "$spec_file" "$rpm_topdir/SPECS/sona-music.spec"

rpmbuild -bb \
    --define "_topdir $rpm_topdir" \
    --define "package_version $rpm_version" \
    "$rpm_topdir/SPECS/sona-music.spec"

rpm_file="$(find "$rpm_topdir/RPMS" -type f -name 'sona-music-*.rpm' -print -quit)"
if [[ -z "$rpm_file" ]]; then
    echo "rpmbuild completed without producing an RPM" >&2
    exit 1
fi

mkdir -p "$output_dir"
install -m0644 "$rpm_file" "$output_dir/$(basename -- "$rpm_file")"
echo "RPM created: $output_dir/$(basename -- "$rpm_file")"
