// The text input contract is checked without a real window: a fake backend
// feeds a fake client so both sides can change independently of IMM32 or TSF.

#include "../test_check.h"

#include <string>
#include <vector>

#include "nopeui/base/text_input.h"

namespace {

class RecordingClient final : public nopeui::TextInputClient {
public:
    void OnCompositionStart() noexcept override {
        events_.push_back(L"start");
    }
    void OnCompositionUpdate(std::wstring_view text) noexcept override {
        events_.push_back(L"update:" + std::wstring(text));
    }
    void OnCompositionCommit(std::wstring_view text) noexcept override {
        events_.push_back(L"commit:" + std::wstring(text));
    }
    void OnCompositionCancel() noexcept override {
        events_.push_back(L"cancel");
    }
    nopeui::Point CandidateAnchor() const noexcept override {
        return nopeui::Point{12.0f, 30.0f};
    }
    nopeui::TextInputOptions InputOptions() const noexcept override {
        return {nopeui::TextInputKind::Multiline};
    }

    const std::vector<std::wstring>& Events() const noexcept {
        return events_;
    }

private:
    std::vector<std::wstring> events_;
};

class FakeTextInput final : public nopeui::TextInput {
public:
    void SetClient(nopeui::TextInputClient* client) noexcept override {
        client_ = client;
    }
    nopeui::TextInputClient* Client() const noexcept override {
        return client_;
    }
    void BeginComposition() noexcept override {
        if (client_ != nullptr) {
            client_->OnCompositionStart();
        }
    }
    void UpdateComposition(nopeui::TextInputChanges changes) noexcept override {
        if (client_ == nullptr) {
            return;
        }
        if (changes.result) {
            client_->OnCompositionCommit(L"result");
        }
        if (changes.composition) {
            client_->OnCompositionUpdate(L"preview");
        }
    }
    void EndComposition() noexcept override {
        if (client_ != nullptr) {
            client_->OnCompositionCancel();
        }
    }
    void CancelComposition() noexcept override {
        EndComposition();
    }
    void UpdateCandidateAnchor() noexcept override {
        if (client_ != nullptr) {
            anchor_ = client_->CandidateAnchor();
            options_ = client_->InputOptions();
        }
    }
    void SetDpiScale(float dpi_scale) noexcept override {
        dpi_scale_ = dpi_scale;
    }

    nopeui::Point Anchor() const noexcept {
        return anchor_;
    }
    nopeui::TextInputKind Kind() const noexcept {
        return options_.kind;
    }
    float DpiScale() const noexcept {
        return dpi_scale_;
    }

private:
    nopeui::TextInputClient* client_ = nullptr;
    nopeui::Point anchor_{};
    nopeui::TextInputOptions options_{};
    float dpi_scale_ = 1.0f;
};

}  // namespace

int main() {
    RecordingClient client;
    FakeTextInput input;
    NOPEUI_CHECK(input.Client() == nullptr);
    input.SetClient(&client);
    NOPEUI_CHECK(input.Client() == &client);

    input.BeginComposition();
    nopeui::TextInputChanges changes;
    changes.composition = true;
    input.UpdateComposition(changes);
    changes.composition = false;
    changes.result = true;
    input.UpdateComposition(changes);
    input.EndComposition();
    input.CancelComposition();

    const std::vector<std::wstring> expected = {
        L"start",
        L"update:preview",
        L"commit:result",
        L"cancel",
        L"cancel",
    };
    NOPEUI_CHECK(client.Events() == expected);

    input.UpdateCandidateAnchor();
    NOPEUI_CHECK(input.Anchor().x == 12.0f);
    NOPEUI_CHECK(input.Anchor().y == 30.0f);
    NOPEUI_CHECK(input.Kind() == nopeui::TextInputKind::Multiline);

    input.SetDpiScale(1.5f);
    NOPEUI_CHECK(input.DpiScale() == 1.5f);

    const nopeui::Point anchor = nopeui::ScaleCandidateAnchor(
        nopeui::Point{100.0f, 200.0f}, 1.5f);
    NOPEUI_CHECK(anchor.x == 150.0f);
    NOPEUI_CHECK(anchor.y == 300.0f);
    const nopeui::Point scaled = nopeui::ScaleCandidateAnchor(
        nopeui::Point{100.0f, 200.0f}, 0.0f);
    NOPEUI_CHECK(scaled.x == 100.0f);
    NOPEUI_CHECK(scaled.y == 200.0f);

    return 0;
}
