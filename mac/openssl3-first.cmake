# Homebrew links OpenSSL 4 into its shared include folder, which Qt, libpsl and
# others add to the search path. Keep openssl@3, the one we link, ahead of it.
include_directories(BEFORE SYSTEM "${OPENSSL_ROOT_DIR}/include")
