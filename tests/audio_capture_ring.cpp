#include "audio_capture_ring.hpp"
#include <cassert>
#include <vector>
int main() {
    AudioCaptureRing ring;
    std::vector<float> input(2*8192), output(2*8192);
    for(size_t i=0;i<input.size();i++) input[i]=float(i);
    assert(!ring.pop(output.data(),192));
    ring.push(input.data(),8192);
    ring.push(input.data(),192); // full: dropped
    assert(ring.pop(output.data(),8192));
    assert(input==output);
    assert(!ring.pop(output.data(),1));
    ring.push(input.data(),192); // wrap
    assert(ring.pop(output.data(),192));
    for(size_t i=0;i<384;i++) assert(output[i]==input[i]);
    ring.push(nullptr,192);
    assert(ring.pop(output.data(),192));
    for(size_t i=0;i<384;i++) assert(output[i]==0);
}
