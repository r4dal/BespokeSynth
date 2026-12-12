# Opens zip files in the Windows build, with whichever tool the runner has. Source it from a bash step.
# Not every runner image has unzip.

if command -v unzip > /dev/null; then
  ZIP_TOOL=unzip
elif command -v 7z > /dev/null; then
  ZIP_TOOL=7z
elif command -v python3 > /dev/null; then
  ZIP_TOOL=python3
elif command -v python > /dev/null; then
  ZIP_TOOL=python
else
  echo "::error::Found no tool to open zip files (unzip, 7z or python)."
  return 1
fi

# Succeeds when the zip is complete and not damaged.
zip_test() {
  [ -f "$1" ] || return 1
  local rc=0
  case "$ZIP_TOOL" in
    unzip)
      unzip -tq "$1" > /dev/null 2>&1 || rc=$?
      # unzip exits with 1 for warnings, and the zip is fine.
      [ "$rc" -le 1 ]
      ;;
    7z)
      7z t -y -bd "$1" > /dev/null 2>&1
      ;;
    *)
      "$ZIP_TOOL" -c "import sys, zipfile; sys.exit(0 if zipfile.ZipFile(sys.argv[1]).testzip() is None else 1)" "$1" > /dev/null 2>&1
      ;;
  esac
}

# zip_extract <zip> <folder>
zip_extract() {
  case "$ZIP_TOOL" in
    unzip)
      unzip -q "$1" -d "$2" || [ $? -eq 1 ]
      ;;
    7z)
      7z x -y -bd -o"$2" "$1" > /dev/null
      ;;
    *)
      "$ZIP_TOOL" -c "import sys, zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])" "$1" "$2"
      ;;
  esac
}
