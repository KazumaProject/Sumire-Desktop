#include "InputScopeEvaluator.h"
#include <cassert>
#include <initializer_list>

int main()
{
    InputScopeEvaluator evaluator;
    InputModeState state;
    InputMode overrideMode = InputMode::DirectInput;
    for (auto mode : {InputMode::Hiragana, InputMode::DirectInput, InputMode::FullwidthKatakana})
    {
        state.SetUserInputMode(mode);
        for (auto scope : {IS_URL, IS_SEARCH, IS_SEARCH_INCREMENTAL})
        {
            assert(!evaluator.EvaluateInputScopeValue(scope, &overrideMode));
            state.ClearInputScopeOverride();
            assert(state.GetEffectiveInputMode() == mode);
        }
        for (auto scope : {IS_PASSWORD, IS_NUMERIC_PASSWORD, IS_NUMERIC_PIN,
                           IS_ALPHANUMERIC_PIN, IS_ALPHANUMERIC_PIN_SET, IS_NUMBER})
        {
            assert(evaluator.EvaluateInputScopeValue(scope, &overrideMode));
            assert(overrideMode == InputMode::DirectInput);
            state.SetInputScopeOverride(overrideMode);
            assert(state.GetEffectiveInputMode() == InputMode::DirectInput);
        }
        state.ClearInputScopeOverride();
        assert(state.GetEffectiveInputMode() == mode);
    }
}
