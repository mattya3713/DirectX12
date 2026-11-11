#include <Windows.h>
#include "99_Utility/ComPtr/ComPtr.h"

class TestUnknown final : public IUnknown
{
public:
    ULONG Count = 1;
    bool UsedAfterRelease = false;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** Out) override
    {
        if (Count == 0) { UsedAfterRelease = true; return E_FAIL; }
        *Out = static_cast<IUnknown*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++Count; }
    ULONG STDMETHODCALLTYPE Release() override { return --Count; }
};

int main()
{
    TestUnknown object{};
    MyComPtr<IUnknown> ptr{};
    ptr.Attach(&object);
    const HRESULT result = ptr.As(ptr);
    if (object.UsedAfterRelease || FAILED(result) || object.Count != 1 || ptr.Get() != &object) { return 1; }
    ptr.Reset();
    if (object.Count != 0) { return 2; }

    TestUnknown moved_object{};
    TestUnknown replaced_object{};
    MyComPtr<IUnknown> source{};
    source.Attach(&moved_object);
    MyComPtr<IUnknown> moved{ std::move(source) };
    if (source || moved.Get() != &moved_object || moved_object.Count != 1) { return 3; }

    MyComPtr<IUnknown> destination{};
    destination.Attach(&replaced_object);
    destination = std::move(moved);
    if (moved || &*destination != &moved_object || moved_object.Count != 1 || replaced_object.Count != 0) { return 4; }
    IUnknown** output = destination.ReleaseAndGetAddressOf();
    if (!output || *output || destination || moved_object.Count != 0) { return 5; }

    TestUnknown output_object{};
    *output = &output_object;
    IUnknown* raw = destination.Detach();
    if (destination || raw != &output_object || output_object.Count != 1) { return 6; }
    raw->Release();
    return output_object.Count == 0 ? 0 : 7;
}