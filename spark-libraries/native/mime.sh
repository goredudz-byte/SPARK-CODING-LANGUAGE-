#!/usr/bin/env bash
set -eu
data=${XDG_DATA_HOME:-$HOME/.local/share}
xml="$data/mime/packages/sgcc-sparks.xml"
icon="$data/icons/hicolor/scalable/mimetypes/text-x-sparks.svg"
mkdir -p "$(dirname "$xml")" "$(dirname "$icon")"
if [[ ${1:-} == --remove ]]; then
  rm -f "$xml" "$icon"
else
  if [[ -f $HOME/Downloads/spark.svg ]]; then
    sed '/<svg /{ /viewBox=/!s/<svg /<svg viewBox="0 0 2048 2048" /; }' "$HOME/Downloads/spark.svg" > "$icon"
  fi
  cat >"$xml" <<'XML'
<?xml version="1.0" encoding="UTF-8"?>
<mime-info xmlns="http://www.freedesktop.org/standards/shared-mime-info">
 <mime-type type="text/x-sparks">
  <comment>Sparks source code</comment>
  <sub-class-of type="text/plain"/>
  <icon name="text-x-sparks"/>
  <generic-icon name="text-x-generic"/>
  <glob pattern="*.sp" weight="100"/>
 </mime-type>
</mime-info>
XML
fi
update-mime-database "$data/mime"
touch "$data/icons/hicolor"
if command -v kbuildsycoca6 >/dev/null; then kbuildsycoca6 --noincremental; fi
