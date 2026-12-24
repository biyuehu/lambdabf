type Program = [Item, ...Item[]];

type Def = { name: string; expr: Expr };

type Item =
	| { _tag: "Def"; def: Def }
	| { _tag: "Load"; path: string }
	| { _tag: "If"; ident: string; not: boolean; then: Item[]; else: Item[] };

type Expr =
	| { _tag: "Ident"; ident: string }
	| { _tag: "Prim"; prim: Prim }
	| { _tag: "Lam"; param: string; body: Expr }
	| { _tag: "App"; fn: Expr; arg: Expr };

type Prim =
	| "INC"
	| "DEC"
	| "RIGHT"
	| "LEFT"
	| "OUT"
	| "IN"
	| "ISZ"
	| "IntrinsicPeek"
	| "IntrinsicClear";
