#include "UseAfterMoveCheck.h"

#include "clang/ASTMatchers/ASTMatchers.h"
#include "clang/AST/Expr.h"
#include "clang/AST/Stmt.h"
#include "clang/AST/Decl.h"

#include <unordered_map>

using namespace clang;
using namespace clang::ast_matchers;

namespace {

// Track moved-from variables per function
struct FunctionState {
    std::unordered_set<const VarDecl*> movedVars;
};

std::unordered_map<const FunctionDecl*, FunctionState> stateMap;

// Check std::move / std::forward
bool isMoveLikeCall(const CallExpr* call) {

    if (!call) return false;

    const FunctionDecl* callee = call->getDirectCallee();
    if (!callee) return false;

    std::string name = callee->getNameAsString();

    return (name == "move" || name == "forward");
}

// Extract variable from expression
const VarDecl* getVarFromExpr(const Expr* expr) {

    expr = expr->IgnoreParenImpCasts();

    if (const auto* declRef = dyn_cast<DeclRefExpr>(expr)) {
        return dyn_cast<VarDecl>(declRef->getDecl());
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

void UseAfterMoveCheck::registerMatchers(MatchFinder &finder) {

    finder.addMatcher(functionDecl(isDefinition()).bind("func"), this);

    finder.addMatcher(callExpr().bind("call"), this);

    finder.addMatcher(binaryOperator().bind("binop"), this);

    finder.addMatcher(declRefExpr().bind("use"), this);
}

void UseAfterMoveCheck::run(const MatchFinder::MatchResult &result) {

    const auto *SM = result.SourceManager;

    // ============================
    // 🔹 INIT FUNCTION STATE
    // ============================
    if (const auto *func =
            result.Nodes.getNodeAs<FunctionDecl>("func")) {

        stateMap[func] = FunctionState{};
        return;
    }

    const FunctionDecl* currentFunc = nullptr;

    // Find enclosing function
    if (!result.Context->getParents(*result.Nodes.getMap().begin()->second.get<Stmt>()).empty()) {
        for (auto &p : result.Context->getParents(*result.Nodes.getMap().begin()->second.get<Stmt>())) {
            if (const auto *f = p.get<FunctionDecl>()) {
                currentFunc = f;
                break;
            }
        }
    }

    if (!currentFunc) return;

    auto &state = stateMap[currentFunc];

    // ============================
    // 🔹 DETECT MOVE
    // ============================
    if (const auto *call =
            result.Nodes.getNodeAs<CallExpr>("call")) {

        if (!isMoveLikeCall(call))
            return;

        if (call->getNumArgs() == 0)
            return;

        const VarDecl* var = getVarFromExpr(call->getArg(0));

        if (!var)
            return;

        if (isUniquePtr(var))
            return;

        state.movedVars.insert(var);
        return;
    }

    // ============================
    // 🔹 ASSIGNMENT RESET
    // ============================
    if (const auto *binop =
            result.Nodes.getNodeAs<BinaryOperator>("binop")) {

        if (!binop->isAssignmentOp())
            return;

        const VarDecl* var = getVarFromExpr(binop->getLHS());

        if (!var)
            return;

        // assignment resets state
        state.movedVars.erase(var);
        return;
    }

    // ============================
    // 🔹 USE AFTER MOVE
    // ============================
    if (const auto *use =
            result.Nodes.getNodeAs<DeclRefExpr>("use")) {

        const VarDecl* var =
            dyn_cast<VarDecl>(use->getDecl());

        if (!var)
            return;

        if (state.movedVars.find(var) == state.movedVars.end())
            return;

        if (isUniquePtr(var))
            return;

        // Skip LHS of assignment
        const auto &parents =
            result.Context->getParents(*use);

        for (const auto &p : parents) {
            if (const auto *bin =
                    p.get<BinaryOperator>()) {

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
