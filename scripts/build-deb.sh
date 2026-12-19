#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
default_version="$(sed -n 's/^project(SonaMusic VERSION \([0-9.]*\).*/\1/p' "$project_root/CMakeLists.txt" | head -n1)"
deb_version="${1:-$default_version}"
distro_tag="${2:-}"

if [[ -z "$deb_version" ]]; then
    echo "Failed to determine project version from $project_root/CMakeLists.txt" >&2
    exit 1
fi

if [[ ! "$deb_version" =~ ^[0-9]+([.][0-9]+)*$ ]]; then
    echo "DEB version must contain only numeric components, for example: 0.2.12" >&2
    exit 2
fi

if [[ -n "$distro_tag" && ! "$distro_tag" =~ ^[a-z0-9._-]+$ ]]; then
    echo "Distro tag may only contain lowercase letters, digits, '.', '_', or '-'" >&2
    exit 2
fi

for command_name in cmake ninja dpkg-deb dpkg-shlibdeps dpkg strip desktop-file-validate; do
    if ! command -v "$command_name" >/dev/null 2>&1; then
        echo "Required command is missing: $command_name" >&2
        exit 1
    fi
done

desktop_file="$project_root/packaging/sona-music.desktop"
icon_file="$project_root/assets/app/sona-music.svg"
license_file="$project_root/LICENSE"
qt_src_dir="$project_root"
qt_build_dir="$project_root/build-deb"
binary_file="$qt_build_dir/sona-music"
output_dir="$project_root/dist"
deb_arch="$(dpkg --print-architecture)"
deb_workdir="$(mktemp -d)"
stage_dir="$deb_workdir/pkg"

cleanup() {
    rm -rf -- "$deb_workdir"
}
trap cleanup EXIT

desktop-file-validate "$desktop_file"

cmake -S "$qt_src_dir" -B "$qt_build_dir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_SKIP_RPATH=ON -DBUILD_TESTING=OFF
cmake --build "$qt_build_dir"

install -Dm0755 "$binary_file" "$stage_dir/usr/bin/sona-music"
strip --strip-unneeded "$stage_dir/usr/bin/sona-music"
install -Dm0644 "$desktop_file" "$stage_dir/usr/share/applications/sona-music.desktop"
install -Dm0644 "$icon_file" "$stage_dir/usr/share/icons/hicolor/scalable/apps/sona-music.svg"
install -Dm0644 "$license_file" "$stage_dir/usr/share/doc/sona-music/copyright"

mkdir -p "$deb_workdir/debian"
cat > "$deb_workdir/debian/control" <<'EOF'
Source: sona-music

Package: sona-music
Architecture: any
EOF

shlibs_line="$(cd "$deb_workdir" && dpkg-shlibdeps -O "$stage_dir/usr/bin/sona-music")"
shlibs_depends="${shlibs_line#shlibs:Depends=}"

extra_depends=(
    "libqt6multimedia6"
    "libqt6svg6"
    "qml6-module-qtqml"
    "qml6-module-qtqml-models"
    "qml6-module-qtqml-workerscript"
    "qml6-module-qtquick"
    "qml6-module-qtquick-controls"
    "qml6-module-qtquick-shapes"
    "qml6-module-qtquick-templates"
    "qml6-module-qtquick-window"
)

declare -A seen_depends=()
merged_depends=()
IFS=',' read -r -a raw_shlibs <<< "$shlibs_depends"
for dep in "${raw_shlibs[@]}"; do
    dep="$(printf '%s' "$dep" | sed 's/^[[:space:]]*//;s/[[:space:]]*$//')"
    [[ -z "$dep" ]] && continue
    pkg_name="${dep%%[[:space:]\(]*}"
    if [[ -z "${seen_depends[$pkg_name]+x}" ]]; then
        seen_depends["$pkg_name"]=1
        merged_depends+=("$dep")
    fi
done
for dep in "${extra_depends[@]}"; do
    pkg_name="${dep%%[[:space:]\(]*}"
    if [[ -z "${seen_depends[$pkg_name]+x}" ]]; then
        seen_depends["$pkg_name"]=1
        merged_depends+=("$dep")
    fi
done

depends_value=""
for dep in "${merged_depends[@]}"; do
    if [[ -n "$depends_value" ]]; then
        depends_value+=", "
    fi
    depends_value+="$dep"
done

installed_size="$(du -sk "$stage_dir" | awk '{print $1}')"

mkdir -p "$stage_dir/DEBIAN"
cat > "$stage_dir/DEBIAN/control" <<EOF
Package: sona-music
Version: ${deb_version}-1
Section: sound
Priority: optional
Architecture: ${deb_arch}
Maintainer: Sona Music contributors <noreply@github.com>
Installed-Size: ${installed_size}
Depends: ${depends_value}
Recommends: qt6-wayland, qt6-image-formats-plugins, libavcodec-extra
Replaces: gpui-apple-music (<< 1.0)
Breaks: gpui-apple-music (<< 1.0)
Homepage: https://github.com/washyda/sona-music
Description: Modern Qt 6 desktop music player for Navidrome and OpenSubsonic
 Sona Music is a modern C++20 and Qt 6 Quick desktop player for Navidrome and
 OpenSubsonic servers, featuring 160Hz GPU-accelerated rendering, a 3D vinyl
 record shelf, Coverflow, synchronized dual-language lyrics, and system tray
 integration.
EOF

if [[ -n "$distro_tag" ]]; then
    deb_filename="sona-music_${deb_version}-1_${distro_tag}_${deb_arch}.deb"
else
    deb_filename="sona-music_${deb_version}-1_${deb_arch}.deb"
fi

dpkg-deb --root-owner-group --build "$stage_dir" "$deb_workdir/$deb_filename"

mkdir -p "$output_dir"
install -m0644 "$deb_workdir/$deb_filename" "$output_dir/$deb_filename"
echo "DEB created: $output_dir/$deb_filename"
