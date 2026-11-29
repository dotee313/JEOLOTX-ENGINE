#!/bin/sh
# =============================================================================
#  push.sh - ينشئ مستودع JEOLOTX-ENGINE (إن لم يكن موجوداً) ويدفع الفرع main
#  الاستخدام:  GITHUB_TOKEN=ghp_xxx ./tools/push.sh
#  التوكن لا يُخزّن في .git/config: يُمرَّر كرأس HTTP لمرة واحدة فقط.
# =============================================================================
set -eu

OWNER="dotee313"
REPO="JEOLOTX-ENGINE"
BRANCH="main"

if [ -z "${GITHUB_TOKEN:-}" ]; then
    echo "يرجى ضبط المتغير GITHUB_TOKEN بتوكن صالح له صلاحية repo (أو Contents: write)." >&2
    echo "مثال: GITHUB_TOKEN=ghp_xxx ./tools/push.sh" >&2
    exit 1
fi

api() {
    curl -sS -H "Authorization: Bearer $GITHUB_TOKEN" \
         -H "Accept: application/vnd.github+json" \
         -H "X-GitHub-Api-Version: 2022-11-28" "$@"
}

code=$(api -o /tmp/jeolotx_repo.json -w '%{http_code}' \
        "https://api.github.com/repos/$OWNER/$REPO" || true)
echo "repo lookup: HTTP $code"

if [ "$code" = "404" ]; then
    echo "المستودع غير موجود؛ يتم إنشاؤه..."
    api -X POST -H "Content-Type: application/json" \
        -d "{\"name\":\"$REPO\",\"description\":\"JEOLOTX strategy/economy simulation engine built on the uploaded Age of Great Trade fragment\",\"private\":false,\"has_issues\":true}" \
        "https://api.github.com/user/repos" > /tmp/jeolotx_create.json
    echo "تم إنشاء المستودع."
elif [ "$code" != "200" ]; then
    echo "تعذّر التحقق من المستودع. راجع التوكن/الصلاحيات." >&2
    cat /tmp/jeolotx_repo.json >&2 || true
    exit 1
fi

git -C "$(dirname "$0")/.." remote remove origin 2>/dev/null || true
git -C "$(dirname "$0")/.." remote add origin "https://github.com/$OWNER/$REPO.git"
git -C "$(dirname "$0")/.." -c "http.extraHeader=AUTHORIZATION: bearer $GITHUB_TOKEN" \
    push -u origin "HEAD:$BRANCH"

echo "تم الدفع: https://github.com/$OWNER/$REPO"
