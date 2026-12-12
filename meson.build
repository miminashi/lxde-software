project('lxde-software', 'c',
  version : '0.1.1',
  license : 'GPL-2.0-or-later',
  default_options : ['warning_level=2', 'c_std=gnu11'],
  meson_version : '>=1.0.0')

gtk = dependency('gtk+-3.0', version : '>= 3.22')
appstream = dependency('appstream', version : '>= 1.0')
packagekit = dependency('packagekit-glib2', version : '>= 1.2')
libsoup = dependency('libsoup-3.0', version : '>= 3.0')

add_project_arguments(
  '-DI_KNOW_THE_PACKAGEKIT_GLIB2_API_IS_SUBJECT_TO_CHANGE',
  '-Wno-unused-parameter',
  language : 'c')

subdir('app')

install_data('data/io.github.miminashi.LxdeSoftware.desktop',
  install_dir : get_option('datadir') / 'applications')
install_data('data/io.github.miminashi.LxdeSoftware.metainfo.xml',
  install_dir : get_option('datadir') / 'metainfo')
install_man('data/lxde-software.1')
