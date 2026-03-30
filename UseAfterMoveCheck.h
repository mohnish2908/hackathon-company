#include "UseAfterMoveCheck.h"

#include "clang/ASTMatchers/ASTMatchers.h"
#include "clang/AST/Expr.h"
#include "clang/AST/Stmt.h"
#include "clang/AST/Decl.h"

#include <unordered_map>
#include <unordered_set>   // ✅ FIXED

using namespace clang;
using namespace clang::ast_matchers;

namespace {

struct FunctionState {
    std::unordered_set<const VarDecl*> movedVars;
};

std::unordered_map<const FunctionDecl*, FunctionState> stateMap;

// --------------------------------

const FunctionDecl* getEnclosingFunction(ASTContext *context, const Stmt *stmt) {

    const Stmt *current = stmt;

    while (current) {
        auto parents = context->getParents(*current);

        if (parents.empty())
            return nullptr;

        if (const auto *fd = parents[0].get<FunctionDecl>())
            return fd;

        current = parents[0].get<Stmt>();
    }

    return nullptr;
}

// --------------------------------

bool isMoveLikeCall(const CallExpr* call) {

    const FunctionDecl* callee = call->getDirectCallee();
    if (!callee) return false;

    std::string name = callee->getNameAsString();

    return (name == "move" || name == "forward");
}

// --------------------------------

const VarDecl* getVar(const Expr* expr) {

    expr = expr->IgnoreParenImpCasts();

    if (const auto* ref = dyn_cast<DeclRefExpr>(expr)) {
        return dyn_cast<VarDecl>(ref->getDecl());
    }

    return nullptr;
}

// --------------------------------

bool isUniquePtr(const VarDecl* var) {

    if (!var) return false;

    std::string t = var->getType().getAsString();

    return t.find("unique_ptr") != std::string::npos;
}

} // namespace

// =======================================

void UseAfterMoveCheck::registerMatchers(MatchFinder &finder) {

    finder.addMatcher(callExpr().bind("call"), this);

    finder.addMatcher(binaryOperator().bind("assign"), this);

    finder.addMatcher(declRefExpr().bind("use"), this);
}

// =======================================

void UseAfterMoveCheck::run(const MatchFinder::MatchResult &result) {

    const auto *SM = result.SourceManager;
    auto *context = result.Context;

    // ============================
    // 🔹 MOVE DETECTION
    // ============================

    if (const auto *call = result.Nodes.getNodeAs<CallExpr>("call")) {

        if (!isMoveLikeCall(call))
            return;

        if (call->getNumArgs() == 0)
            return;

        const VarDecl* var = getVar(call->getArg(0));
        if (!var) return;

        if (isUniquePtr(var))
            return;

        const FunctionDecl* func = getEnclosingFunction(context, call);
        if (!func) return;

        stateMap[func].movedVars.insert(var);
        return;
    }

    // ============================
    // 🔹 ASSIGNMENT RESET
    // ============================

    if (const auto *bin = result.Nodes.getNodeAs<BinaryOperator>("assign")) {

        if (!bin->isAssignmentOp())
            return;

        const VarDecl* var = getVar(bin->getLHS());
        if (!var) return;

        const FunctionDecl* func = getEnclosingFunction(context, bin);
        if (!func) return;

        stateMap[func].movedVars.erase(var);
        return;
    }

    // ============================
    // 🔹 USE AFTER MOVE
    // ============================

    if (const auto *use = result.Nodes.getNodeAs<DeclRefExpr>("use")) {

        const VarDecl* var = dyn_cast<VarDecl>(use->getDecl());
        if (!var) return;

        const FunctionDecl* func = getEnclosingFunction(context, use);
        if (!func) return;

        auto it = stateMap.find(func);
        if (it == stateMap.end())
            return;

        if (it->second.movedVars.find(var) == it->second.movedVars.end())
            return;

        if (isUniquePtr(var))
            return;

        // Ignore assignment LHS
        auto parents = context->getParents(*use);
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
