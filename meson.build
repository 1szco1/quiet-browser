project('quiet', 'c',
  version: '0.2.4',
  license: 'MIT',
  default_options: ['c_std=c11', 'warning_level=2'])

gtk = dependency('gtk4')
webkit = dependency('webkitgtk-6.0')

executable('quiet', 'src/main.c',
  dependencies: [gtk, webkit],
  install: true)
