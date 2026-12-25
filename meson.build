project('singularity-drivewriter', 'c',
  version: '0.1.0',
  meson_version: '>= 0.59.0'
)

i18n = import('i18n')
add_project_arguments('-DGETTEXT_PACKAGE="singularity-drivewriter"', language: 'c')
subdir('po')

foundation_binary = get_option('foundation_binary')

if get_option('legacy_vala')
  add_languages('vala', native: false)

  gtk_dep      = dependency('sit-1')
  gee_dep      = dependency('gee-0.8')
  gio_dep      = dependency('gio-2.0')
  gio_unix_dep = dependency('gio-unix-2.0')
  posix_dep    = meson.get_compiler('vala').find_library('posix')
  m_dep        = meson.get_compiler('c').find_library('m', required: false)
  lzma_dep     = dependency('liblzma', required: get_option('xz'))
  zstd_dep     = dependency('libzstd', required: get_option('zstd'))

  libsingularity_dep = dependency('singularity-1.0',
    fallback: ['libsingularity', 'libsingularity_dep']
  )

  if not meson.is_subproject() and libsingularity_dep.type_name() == 'internal'
    libsingularity_vapi_dir = join_paths(meson.project_build_root(), 'subprojects', 'libsingularity')
    add_project_arguments(['--vapidir=' + libsingularity_vapi_dir], language: 'vala')
  endif

  bridge_args = []
  bridge_deps = [dependency('glib-2.0')]
  if lzma_dep.found()
    bridge_args += '-DHAVE_LZMA'
    bridge_deps += lzma_dep
  endif
  if zstd_dep.found()
    bridge_args += '-DHAVE_ZSTD'
    bridge_deps += zstd_dep
  endif

  bridge = static_library('decoder-bridge', 'legacy/src/decoder-bridge.c',
    c_args: bridge_args,
    dependencies: bridge_deps)

  bridge_vala_args = ['--vapidir=' + meson.current_source_dir() / 'legacy' / 'vapi', '--pkg=decoderbridge']

  core_sources = files(
    'legacy/src/format.vala',
    'legacy/src/image.vala',
    'legacy/src/writer.vala',
    'legacy/src/udisks.vala',
    'legacy/src/checksum.vala',
  )

  executable('singularity-drivewriter',
    core_sources + files(
      'legacy/src/window.vala',
      'legacy/src/app.vala',
      'legacy/src/agent_intents.vala',
    ),
    vala_args: bridge_vala_args,
    include_directories: include_directories('legacy/src'),
    link_with: bridge,
    dependencies: [gtk_dep, gee_dep, gio_dep, gio_unix_dep, posix_dep, m_dep, libsingularity_dep],
    install: true
  )

  image_test = executable('drivewriter-test',
    core_sources + files('legacy/tests/image_test.vala'),
    vala_args: bridge_vala_args,
    include_directories: include_directories('legacy/src'),
    link_with: bridge,
    dependencies: [gee_dep, gio_dep, gio_unix_dep, posix_dep, m_dep, libsingularity_dep],
  )
  test('image', image_test, env: ['DRIVEWRITER_FIXTURES=' + meson.current_source_dir() / 'singularity-drivewriter' / 'tests' / 'fixtures'])

  checksum_test = executable('checksum-test',
    core_sources + files('legacy/tests/checksum_test.vala'),
    vala_args: bridge_vala_args,
    include_directories: include_directories('legacy/src'),
    link_with: bridge,
    dependencies: [gee_dep, gio_dep, gio_unix_dep, posix_dep, m_dep, libsingularity_dep],
  )
  test('checksum', checksum_test)
elif foundation_binary == ''
  foundationc = find_program('foundationc')
  run_command('foundation', 'package', 'prepare', meson.current_source_dir() / 'singularity-drivewriter', check: true)
  custom_target('singularity-drivewriter',
    output: 'singularity-drivewriter',
    command: [foundationc, 'build', meson.current_source_dir() / 'singularity-drivewriter',
              '--backend', 'llvm', '-o', '@OUTPUT@'],
    build_always_stale: true,
    build_by_default: true,
    install: true,
    install_dir: get_option('bindir')
  )
else
  install_data(foundation_binary,
    rename: 'singularity-drivewriter',
    install_mode: 'rwxr-xr-x',
    install_dir: get_option('bindir')
  )
endif

install_data('data/dev.sinty.drivewriter.desktop',
  install_dir: get_option('datadir') / 'applications'
)

install_data('data/dev.sinty.drivewriter.gschema.xml',
  install_dir: get_option('datadir') / 'glib-2.0' / 'schemas'
)

install_data('data/dev.sinty.drivewriter.json',
  install_dir: get_option('datadir') / 'singularity' / 'app-settings'
)

install_data('data/dev.sinty.drivewriter.write.ini',
  install_dir: get_option('datadir') / 'singularity' / 'files-actions'
)

service_conf = configuration_data()
service_conf.set('bindir', get_option('prefix') / get_option('bindir'))
configure_file(
  input: 'data/dev.sinty.drivewriter.service.in',
  output: 'dev.sinty.drivewriter.service',
  configuration: service_conf,
  install_dir: get_option('datadir') / 'dbus-1' / 'services'
)

install_data('data/icons/dev.sinty.drivewriter.svg',
  install_dir: get_option('datadir') / 'icons' / 'hicolor' / 'scalable' / 'apps'
)

iride = find_program('iride', required: get_option('iride'))
if iride.found()
  custom_target('iride-icon',
    input: 'data/icons/iride/iride.json',
    output: 'dev.sinty.drivewriter.iride',
    depend_files: files(
      'data/icons/iride/layers/000.svg',
      'data/icons/iride/layers/001.svg',
      'data/icons/iride/layers/002.svg',
      'data/icons/iride/layers/003.svg',
      'data/icons/iride/layers/004.svg',
      'data/icons/iride/layers/005.svg',
      'data/icons/iride/layers/006.svg',
      'data/icons/iride/layers/007.svg',
      'data/icons/iride/layers/008.svg',
      'data/icons/iride/layers/009.svg',
      'data/icons/iride/layers/010.svg',
      'data/icons/iride/layers/011.svg',
      'data/icons/iride/layers/012.svg',
      'data/icons/iride/layers/013.svg',
      'data/icons/iride/layers/014.svg',
      'data/icons/iride/layers/015.svg',
    ),
    command: [iride, 'build', meson.current_source_dir() / 'data' / 'icons' / 'iride', '@OUTPUT@'],
    install: true,
    install_dir: get_option('datadir') / 'icons' / 'hicolor' / 'scalable' / 'apps'
  )
endif

install_subdir('guide/C',
  install_dir: get_option('datadir') / 'singularity' / 'help'
)
