#include "../checksum.h"
#include <cassert>

int main() {
    assert(hexDigest(hashText("")) ==
        "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    assert(hexDigest(hashText("abc")) ==
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    assert(hexDigest(hashText("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")) ==
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    FILE* file = std::tmpfile();
    assert(file);
    std::string data(1000000, 'a');
    assert(std::fwrite(data.data(), 1, data.size(), file) == data.size());
    std::rewind(file);
    assert(hexDigest(hashFile(file)) ==
        "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    std::fclose(file);
}
