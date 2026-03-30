#include "UseAfterMoveCheck.h"

#include "clang/ASTMatchers/ASTMatchers.h"
#include "clang/AST/Expr.h"
#include "clang/AST/Decl.h"

#include <unordered_map>
#include <unordered_set>

using namespace clang;
using namespace clang::ast_matchers;

namespace {

// ============================
// 🔹 State per function
// ============================

struct FunctionState {
    std::unordered_set<const VarDecl*> movedVars;
};

std::unordered_map<const FunctionDecl*, FunctionState> stateMap;

// ============================
// 🔹 Helpers
// ============================

// Check std::move / std::forward
bool isMoveLikeCall(const CallExpr* call) {

    if (!call) return false;

    const FunctionDecl* callee = call->getDirectCallee();
    if (!callee) return false;

    std::string name = callee->getNameAsString();

    return (name == "move" || name == "forward");
}

// Extract variable from expression safely
const VarDecl* getVarFromExpr(const Expr* expr) {

    if (!expr) return nullptr;

    expr = expr->IgnoreParenImpCasts();

    if (const auto* ref = dyn_cast<DeclRefExpr>(expr)) {
        const ValueDecl* decl = ref->getDecl();
        if (!decl) return nullptr;

        return dyn_cast<VarDecl>(decl);
    }

    return nullptr;
}

// Allow std::unique_ptr
bool isUniquePtr(const VarDecl* var) {

    if (!var) return false;

    std::string type = var->getType().getAsString();

    return type.find("unique_ptr") != std::string::npos;
}

} // namespace

// ============================
// 🔹 Register Matchers
// ============================

void UseAfterMoveCheck::registerMatchers(MatchFinder &finder) {

    finder.addMatcher(
        callExpr().bind("call"),
        this
    );

    finder.addMatcher(
        binaryOperator().bind("assign"),
        this
    );

    finder.addMatcher(
        declRefExpr().bind("use"),
        this
    );
}

// ============================
// 🔹 Run
// ============================

void UseAfterMoveCheck::run(const MatchFinder::MatchResult &result) {

    const auto *SM = result.SourceManager;

    // ============================
    // 🔹 MOVE DETECTION
    // ============================

    if (const auto *call = result.Nodes.getNodeAs<CallExpr>("call")) {

        if (!call) return;

        if (!isMoveLikeCall(call))
            return;

        if (call->getNumArgs() == 0)
            return;

        const VarDecl* var = getVarFromExpr(call->getArg(0));
        if (!var) return;

        if (isUniquePtr(var))
            return;

        const FunctionDecl* func = result.Context->getParents(*call)[0].get<FunctionDecl>();
        if (!func) return;

        stateMap[func].movedVars.insert(var);
        return;
    }

    // ============================
    // 🔹 ASSIGNMENT RESET
    // ============================

    if (const auto *bin = result.Nodes.getNodeAs<BinaryOperator>("assign")) {

        if (!bin) return;

        if (!bin->isAssignmentOp())
            return;

        const VarDecl* var = getVarFromExpr(bin->getLHS());
        if (!var) return;

        const FunctionDecl* func = result.Context->getParents(*bin)[0].get<FunctionDecl>();
        if (!func) return;

        stateMap[func].movedVars.erase(var);
        return;
    }

    // ============================
    // 🔹 USE AFTER MOVE
    // ============================

    if (const auto *use = result.Nodes.getNodeAs<DeclRefExpr>("use")) {

        if (!use) return;

        const ValueDecl* decl = use->getDecl();
        if (!decl) return;

        const VarDecl* var = dyn_cast<VarDecl>(decl);
        if (!var) return;

        const FunctionDecl* func = result.Context->getParents(*use)[0].get<FunctionDecl>();
        if (!func) return;

        auto it = stateMap.find(func);
        if (it == stateMap.end())
            return;

        if (it->second.movedVars.find(var) == it->second.movedVars.end())
            return;

        if (isUniquePtr(var))
            return;

        // Ignore assignment LHS
        auto parents = result.Context->getParents(*use);
        if (!parents.empty()) {
            if (const auto *bin = parents[0].get<BinaryOperator>()) {
                if (bin->isAssignmentOp() &&
                    bin->getLHS()->IgnoreParenImpCasts() == use)
                    return;
            }
        }

        MyDiagnostic::report(
            *SM,
            use->getExprLoc(),
            name(),
            "Object used after being moved-from"
        );
    }
}
