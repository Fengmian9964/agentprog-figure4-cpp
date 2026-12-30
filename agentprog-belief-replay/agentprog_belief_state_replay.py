"""Replay the upstream AgentProg workflow on a deterministic expense-form fixture."""

import argparse
import json
import logging
import re
import subprocess
import sys
from pathlib import Path
from types import SimpleNamespace


PINNED_COMMIT = "ef5e2998ac2defa86e0dc4c13e7e00d595e1e7cf"
PENDING_STATE = "Expense B is pending until its confirmation dialog is accepted."
PENDING_PLAN = "Accept the open confirmation dialog before continuing."
SAVED_STATE = "Expense B is saved."
VERIFIED_STATE = "Expense B is saved and its receipt is verified."
BELIEF_SECTION = re.compile(r"The current belief state:\s*```\s*(.*?)\s*```", re.DOTALL)
CURRENT_STEP = re.compile(r"^(.+?)\s+# <-- current step$", re.MULTILINE)
PROMPT_MODE = re.compile(r"^Mode: (.+)$", re.MULTILINE)
FIXTURE_SCREEN = re.compile(r"^fixture_screen: '([^']+)'$", re.MULTILINE)
WORKFLOW = "Save expense B.\nVerify the receipt for expense B."


def scripted_turns():
    return (
        ("generate_open", "The expense form is open.", "Click Save.", "Open the confirmation dialog.",
         "Inspect the result of clicking Save.", "fixture_screen = 'confirmation_dialog'"),
        ("review_open", "The confirmation dialog is open.", "The expense is still pending.", PENDING_STATE,
         PENDING_PLAN, "hold"),
        ("generate_confirm", "The confirmation dialog is open.", "Confirm the save.", PENDING_STATE,
         PENDING_PLAN, "fixture_screen = 'saved'"),
        ("review_confirm", "The receipt is visible.", "The expense is saved.", SAVED_STATE,
         "Move to the receipt verification step.", "continue"),
        ("generate_verify", "The receipt is visible.", "Check that the saved expense has a receipt.", SAVED_STATE,
         "Verify the saved status.", "fixture_verified = fixture_screen == 'saved'"),
        ("review_verify", "The saved status is verified.", "The workflow is complete.", VERIFIED_STATE,
         "Finish this workflow.", "continue"),
    )


def replay(enabled):
    from agentprog.plan.code_exec.workflow.core.agentprog import WorkflowEvent, run_workflow
    from agentprog.plan.code_exec.workflow.workflow_prompts.workflow_prompt_set import (
        CoTMobileWorkflowPromptSet,
        CoTMobileWorkflowPromptSetWithBeliefState,
    )

    config = SimpleNamespace(
        cache_mode=False, use_belief_state=enabled, show_dashboard=False, fold_dashboard=False
    )
    prompt_set_class = CoTMobileWorkflowPromptSetWithBeliefState if enabled else CoTMobileWorkflowPromptSet
    prompt_set = prompt_set_class(get_framework_prompt=lambda: "Offline expense form", get_example_prompt=lambda: "")
    turns = scripted_turns()
    trace = []
    model = None

    def remember_model(_event, root):
        nonlocal model
        model = root.workflow_system.model

    def fixed_model_response(messages):
        name, observation, thought, state, plan, action = turns[len(trace)]
        prompt = "\n".join(
            part["text"]
            for message in messages
            for part in message["content"]
            if part["type"] == "text"
        )
        state_match = BELIEF_SECTION.search(prompt)
        step_match = CURRENT_STEP.search(prompt)
        # The belief-state template contains example mode headings before the actual mode.
        mode_headings = PROMPT_MODE.findall(prompt)
        variables = prompt.partition("\nData & variables:\n")[2].partition("\nPython context:\n")[0]
        screen_match = FIXTURE_SCREEN.search(variables)
        trace.append({
            "turn": name,
            "workflow_step": step_match.group(1) if step_match else None,
            "query_mode": mode_headings[-1] if mode_headings else None,
            "action_from_fixture": action,
            "state_in_core_before_query": model.belief_state.belief_state_str,
            "plan_in_core_before_query": model.belief_state.plan,
            "state_in_prompt": state_match.group(1) if state_match else None,
            "fixture_screen_in_prompt": screen_match.group(1) if screen_match else None,
        })
        if enabled:
            return (
                f"--- Observation ---\n{observation}\n--- Thought ---\n{thought}\n"
                f"--- Updated Belief State ---\n{state}\n--- Judgement ---\n{thought}\n"
                f"--- Plan ---\n{plan}\n--- Action ---\n{action}"
            )
        return f"--- Thought ---\n{thought}\n--- Action ---\n{action}"

    result = run_workflow(
        config=config,
        get_openai_response=fixed_model_response,
        task_description="Save one synthetic expense.",
        workflow_script=WORKFLOW,
        workflow_prompt_set=prompt_set,
        inject_global_vars={"fixture_screen": "form"},
        workflow_event_dict={WorkflowEvent.before_workflow_execution: [remember_model]},
    )
    return {
        "belief_state_enabled": enabled,
        "turns": trace,
        "final_fixture_screen": result.global_variables["fixture_screen"],
        "fixture_verified": result.global_variables.get("fixture_verified"),
        "final_belief_state": model.belief_state.belief_state_str,
    }


def verify(enabled, disabled):
    expected_turns = [(name, action) for name, _, _, _, _, action in scripted_turns()]
    save_step, verify_step = WORKFLOW.splitlines()
    for run in (enabled, disabled):
        actual_turns = [(turn["turn"], turn["action_from_fixture"]) for turn in run["turns"]]
        actual_steps = [turn["workflow_step"] for turn in run["turns"]]
        actual_modes = [turn["query_mode"] for turn in run["turns"]]
        actual_screens = [turn["fixture_screen_in_prompt"] for turn in run["turns"]]
        if (
            actual_turns != expected_turns
            or actual_steps != [save_step] * 4 + [verify_step] * 2
            or actual_modes != ["Code generation", "Workflow Status Update"] * 3
            or actual_screens != ["form", "confirmation_dialog", "confirmation_dialog", "saved", "saved", "saved"]
            or run["final_fixture_screen"] != "saved"
            or run["fixture_verified"] is not True
        ):
            raise RuntimeError("The upstream executor did not complete the fixed action sequence.")

    after_hold = enabled["turns"][2]
    if (
        after_hold["state_in_core_before_query"] != PENDING_STATE
        or after_hold["plan_in_core_before_query"] != PENDING_PLAN
        or after_hold["state_in_prompt"] != PENDING_STATE
        or enabled["turns"][4]["state_in_prompt"] != SAVED_STATE
        or enabled["final_belief_state"] != VERIFIED_STATE
    ):
        raise RuntimeError("The enabled path did not preserve and reinsert the expected state.")
    if (
        any(turn["state_in_prompt"] is not None for turn in disabled["turns"])
        or disabled["turns"][2]["state_in_core_before_query"] != ""
        or disabled["turns"][2]["plan_in_core_before_query"] != ""
        or disabled["final_belief_state"] != ""
    ):
        raise RuntimeError("The disabled path unexpectedly preserved or emitted belief state.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--upstream", type=Path, required=True, help="Path to the upstream Git checkout")
    parser.add_argument("--result", type=Path, required=True, help="Path for the JSON trace")
    args = parser.parse_args()

    upstream = args.upstream.resolve()
    commit = subprocess.check_output(
        ["git", "-C", str(upstream), "rev-parse", "HEAD"], text=True
    ).strip()
    if commit != PINNED_COMMIT:
        raise RuntimeError(f"Expected upstream commit {PINNED_COMMIT}, got {commit}.")
    sys.path.insert(0, str(upstream))
    logging.disable(logging.INFO)

    enabled = replay(enabled=True)
    disabled = replay(enabled=False)
    verify(enabled, disabled)
    report = {
        "upstream_commit": commit,
        "python": sys.version.split()[0],
        "method": "upstream workflow with deterministic local responses",
        "result": "PASS",
        "runs": [enabled, disabled],
    }
    args.result.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print("PASS: both groups finished the fixture. The enabled group reinserted the belief state.")
    print(f"Trace: {args.result}")


if __name__ == "__main__":
    main()
