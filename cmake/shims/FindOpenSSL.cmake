# Used only with DAH_BUNDLED_DEPS=ON (see cmake/dah_bundled_deps.cmake).
#
# The toolkit's kernel calls find_package(OpenSSL REQUIRED) and links
# OpenSSL::Crypto, but implements its crypto (SHA-1, HMAC-SHA1, RC4) in software
# and references no OpenSSL symbol. This answers the find_package with an empty
# target, so the binary neither links OpenSSL nor needs it installed to build.
# If the toolkit ever starts calling OpenSSL, the link fails with undefined
# symbols: remove this shim then and link OpenSSL statically.
set(OPENSSL_FOUND TRUE)
set(OpenSSL_FOUND TRUE)
set(OPENSSL_VERSION "0.0.0-not-linked")
set(OPENSSL_INCLUDE_DIR "")
set(OPENSSL_LIBRARIES "")
set(OPENSSL_CRYPTO_LIBRARY "")
foreach(_t Crypto SSL)
    if(NOT TARGET OpenSSL::${_t})
        add_library(OpenSSL::${_t} INTERFACE IMPORTED)
    endif()
endforeach()
