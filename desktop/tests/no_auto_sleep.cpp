#include <QtCore/QSettings>
int main(int argc, char **argv) {
  if (argc != 2) return 1;
  QSettings file(argv[1], QSettings::IniFormat);
  file.setValue("look", QVariantMap{{"sleep", 0}});
  file.sync();
  return file.status() == QSettings::NoError ? 0 : 1;
}
