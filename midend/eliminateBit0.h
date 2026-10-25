/*
SPDX-FileCopyrightText: 2026 Nvidia Corporation

SPDX-License-Identifier: Apache-2.0

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
*/

#ifndef MIDEND_ELIMINATEBIT0_H_
#define MIDEND_ELIMINATEBIT0_H_

#include "has_side_effects.h"

namespace P4 {

class EliminateBit0 : public Transform {
 public:
    enum flags_t { FromTypes = 1, FromArgs = 2, FromReturns = 4 } flags;
    explicit EliminateBit0(flags_t fl = static_cast<flags_t>(0)) : flags(fl) {}

 private:
    static bool isBit0(const IR::Type *type) {
        if (auto *bt = type->to<IR::Type_Bits>()) return bt->size == 0;
        return false;
    }
    bool hasSideEffects(const IR::Expression *expr) {
        return P4::hasSideEffects(expr, getChildContext()) ? true : false;
    }

    IR::Node *cond(IR::Operation_Relation *rel, bool bit0res) {
        if (isBit0(rel->left->type) && !hasSideEffects(rel))
            return new IR::BoolLiteral(rel->srcInfo, bit0res);
        return rel;
    }
    IR::Node *preorder(IR::Equ *eq) { return cond(eq, true); }
    IR::Node *preorder(IR::Leq *leq) { return cond(leq, true); }
    IR::Node *preorder(IR::Geq *geq) { return cond(geq, true); }
    IR::Node *preorder(IR::Neq *neq) { return cond(neq, false); }
    IR::Node *preorder(IR::Lss *lss) { return cond(lss, false); }
    IR::Node *preorder(IR::Grt *grt) { return cond(grt, false); }

    const IR::Node *preorder(IR::Cast *cast) {
        if (isBit0(cast->expr->type) && !hasSideEffects(cast->expr))
            return IR::Constant::get(cast->type, 0);
        return cast;
    }
    const IR::Node *preorder(IR::Concat *cat) {
        if (isBit0(cat->left->type) && !hasSideEffects(cat->left)) return cat->right;
        if (isBit0(cat->right->type) && !hasSideEffects(cat->right)) return cat->left;
        return cat;
    }

    bool matchZero(const IR::Expression *expr) {
        if (auto *list = expr->to<IR::ListExpression>()) {
            if (list->size() != 1) return false;
            return matchZero(list->components.front());
        } else if (auto *k = expr->to<IR::Constant>()) {
            return k->value == 0;
        } else if (auto *mask = expr->to<IR::Mask>()) {
            return matchZero(mask->left) || matchZero(mask->right);
        } else if (auto *range = expr->to<IR::Range>()) {
            auto *lo = range->left->to<IR::Constant>();
            auto *hi = range->right->to<IR::Constant>();
            return lo && hi && lo->value <= 0 && hi->value >= 0;
        } else if (expr->is<IR::DefaultExpression>()) {
            return true;
        }
        return false;
    }

    const IR::Node *preorder(IR::SelectExpression *sel) {
        if (sel->select->size() == 1 && isBit0(sel->select->components.front()->type)) {
            for (auto *scase : sel->selectCases)
                if (matchZero(scase->keyset)) return scase->state;
        }
        return sel;
    }

    IR::Node *preorder(IR::AssignmentStatement *as) {
        if (isBit0(as->left->type)) {
            if (hasSideEffects(as->left)) return as;
            if (auto *mc = as->right->to<IR::MethodCallExpression>())
                return new IR::MethodCallStatement(mc);
            if (!hasSideEffects(as->right)) return new IR::EmptyStatement;
        }
        return as;
    }

    const IR::Node *preorder(IR::SwitchStatement *ss) {
        if (isBit0(ss->expression->type)) {
            bool getFallthrough;
            for (auto *scase : ss->cases) {
                if (getFallthrough) {
                    if (scase->statement) return scase->statement;
                    continue;
                }
                if (matchZero(scase->label)) {
                    if (scase->statement) return scase->statement;
                    getFallthrough = true;
                    continue;
                }
            }
        }
        return ss;
    }
};

}  // namespace P4

#endif /* MIDEND_ELIMINATEBIT0_H_ */
