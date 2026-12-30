# Имена служебного выпуска и файла в нём; подключают get-occt.sh и keep-occt.sh.
# В имени файла -- отпечаток make-occt.sh: правка скрипта даёт новую сборку.
version=$(sed -n 's/^version=//p' "$here/make-occt.sh")
# Перевод строк приводится к одному виду: git под Windows мог его сменить.
if command -v sha256sum >/dev/null; then print=$(tr -d '\r' < "$here/make-occt.sh" | sha256sum)
else print=$(tr -d '\r' < "$here/make-occt.sh" | shasum -a 256); fi
tag=occt-$version
file=occt-$version-$1-${print:0:12}.tar.gz
