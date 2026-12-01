// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpchess.cpp -- Chess vs simple AI. White from bottom, letters for pieces.
//
// Keys:
//   arrows        move cursor
//   select        pick up / put down piece
//   left soft     new game
//   right soft    exit
#include <e32base.h>
#include <e32std.h>
#include <e32math.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include "fpui.h"

namespace
{
const TUid KUidChess = { 0xE0FB0073 };

enum TPieceType { ENone=0, EPawn=1, EKnight=2, EBishop=3, ERook=4, EQueen=5, EKing=6 };
enum ESide { EWhite=1, EBlack=2 };

struct TPiece
	{
	TInt type; // TPieceType
	TInt side; // 0=empty, 1=white, 2=black
	};

struct TMove
	{
	TInt sr, sc, dr, dc;
	TInt score;
	};

TText PieceChar(const TPiece& p)
	{
	if (!p.type) return ' ';
	const TText w[] = { ' ','P','N','B','R','Q','K' };
	const TText b[] = { ' ','p','n','b','r','q','k' };
	return p.side == EWhite ? w[p.type] : b[p.type];
	}

TInt PieceValue(TInt t)
	{
	switch (t) { case EPawn: return 100; case EKnight: return 320; case EBishop: return 330;
				 case ERook: return 500; case EQueen: return 900; case EKing: return 20000; }
	return 0;
	}
}

class CChessView : public CCoeControl
	{
public:
	void ConstructL(const TRect& aRect)
		{
		CreateWindowL(); SetRect(aRect); ActivateL();
		NewGame();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;
		if (aKey.iCode == EKeyDevice0) { NewGame(); DrawDeferred(); return EKeyWasConsumed; }
		if (aKey.iCode == EKeyDevice1) { static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter(); return EKeyWasConsumed; }
		if (iGameOver) return EKeyWasConsumed;
		if (iTurn != EWhite) return EKeyWasConsumed;

		if (aKey.iCode == EKeyUpArrow) { if (iCurR > 0) iCurR--; }
		else if (aKey.iCode == EKeyDownArrow) { if (iCurR < 7) iCurR++; }
		else if (aKey.iCode == EKeyLeftArrow) { if (iCurC > 0) iCurC--; }
		else if (aKey.iCode == EKeyRightArrow) { if (iCurC < 7) iCurC++; }
		else if (FpUi::IsSelect(aKey.iCode))
			{
			if (!iSelected)
				{
				if (iBoard[iCurR][iCurC].side == EWhite)
					{ iSelR = iCurR; iSelC = iCurC; iSelected = ETrue; GenLegalMoves(EWhite); }
				}
			else
				{
				if (iCurR == iSelR && iCurC == iSelC)
					{ iSelected = EFalse; iNLegal = 0; }
				else if (IsLegalForSelected(iCurR, iCurC))
					{
					DoMove(iSelR, iSelC, iCurR, iCurC);
					iSelected = EFalse; iNLegal = 0;
					iTurn = EBlack;
					CheckGameOver();
					if (!iGameOver)
						{
						AiMove();
						iTurn = EWhite;
						CheckGameOver();
						}
					}
				else if (iBoard[iCurR][iCurC].side == EWhite)
					{ iSelR = iCurR; iSelC = iCurC; GenLegalMoves(EWhite); }
				}
			}
		else return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void NewGame()
		{
		Mem::FillZ(iBoard, sizeof(iBoard));
		static const TInt back[] = { ERook, EKnight, EBishop, EQueen, EKing, EBishop, EKnight, ERook };
		for (TInt c = 0; c < 8; c++)
			{
			iBoard[0][c].type = back[c]; iBoard[0][c].side = EBlack;
			iBoard[1][c].type = EPawn;   iBoard[1][c].side = EBlack;
			iBoard[6][c].type = EPawn;   iBoard[6][c].side = EWhite;
			iBoard[7][c].type = back[c]; iBoard[7][c].side = EWhite;
			}
		iTurn = EWhite; iGameOver = EFalse; iSelected = EFalse; iNLegal = 0;
		iCurR = 6; iCurC = 4;
		iMsg = _L("White's turn");
		iWhiteCap.Zero(); iBlackCap.Zero();
		}

	TBool InBounds(TInt r, TInt c) const { return r >= 0 && r < 8 && c >= 0 && c < 8; }

	TBool IsEnemy(TInt r, TInt c, TInt side) const
		{ return InBounds(r,c) && iBoard[r][c].side != 0 && iBoard[r][c].side != side; }

	TBool IsEmpty(TInt r, TInt c) const
		{ return InBounds(r,c) && iBoard[r][c].side == 0; }

	void AddPseudoMove(TInt sr, TInt sc, TInt dr, TInt dc, TInt side, RArray<TMove>& moves) const
		{
		if (!InBounds(dr,dc)) return;
		const TPiece& dest = iBoard[dr][dc];
		if (dest.side == side) return;
		TMove m; m.sr=sr; m.sc=sc; m.dr=dr; m.dc=dc; m.score=0;
		moves.Append(m);
		}

	void GenPseudoMoves(TInt side, RArray<TMove>& moves) const
		{
		for (TInt r = 0; r < 8; r++)
			for (TInt c = 0; c < 8; c++)
				{
				const TPiece& p = iBoard[r][c];
				if (p.side != side) continue;
				switch (p.type)
					{
					case EPawn:
						{
						TInt dir = (side == EWhite) ? -1 : 1;
						if (IsEmpty(r+dir, c)) { AddPseudoMove(r,c,r+dir,c,side,moves);
							if (((side==EWhite && r==6)||(side==EBlack && r==1)) && IsEmpty(r+2*dir,c))
								AddPseudoMove(r,c,r+2*dir,c,side,moves); }
						if (IsEnemy(r+dir,c-1,side)) AddPseudoMove(r,c,r+dir,c-1,side,moves);
						if (IsEnemy(r+dir,c+1,side)) AddPseudoMove(r,c,r+dir,c+1,side,moves);
						} break;
					case EKnight:
						{
						static const TInt dr[]={-2,-2,-1,-1,1,1,2,2};
						static const TInt dc[]={-1,1,-2,2,-2,2,-1,1};
						for (TInt i=0;i<8;i++) AddPseudoMove(r,c,r+dr[i],c+dc[i],side,moves);
						} break;
					case EBishop:
						{
						static const TInt dr[]={-1,-1,1,1};
						static const TInt dc[]={-1,1,-1,1};
						for (TInt d=0;d<4;d++)
							for (TInt i=1;i<8;i++) {
								TInt nr=r+dr[d]*i, nc=c+dc[d]*i;
								if (!InBounds(nr,nc)||iBoard[nr][nc].side==side) break;
								AddPseudoMove(r,c,nr,nc,side,moves);
								if (iBoard[nr][nc].side) break; }
						} break;
					case ERook:
						{
						static const TInt dr[]={-1,1,0,0};
						static const TInt dc[]={0,0,-1,1};
						for (TInt d=0;d<4;d++)
							for (TInt i=1;i<8;i++) {
								TInt nr=r+dr[d]*i, nc=c+dc[d]*i;
								if (!InBounds(nr,nc)||iBoard[nr][nc].side==side) break;
								AddPseudoMove(r,c,nr,nc,side,moves);
								if (iBoard[nr][nc].side) break; }
						} break;
					case EQueen:
						{
						static const TInt dr[]={-1,-1,-1,0,0,1,1,1};
						static const TInt dc[]={-1,0,1,-1,1,-1,0,1};
						for (TInt d=0;d<8;d++)
							for (TInt i=1;i<8;i++) {
								TInt nr=r+dr[d]*i, nc=c+dc[d]*i;
								if (!InBounds(nr,nc)||iBoard[nr][nc].side==side) break;
								AddPseudoMove(r,c,nr,nc,side,moves);
								if (iBoard[nr][nc].side) break; }
						} break;
					case EKing:
						{
						for (TInt dr=-1;dr<=1;dr++)
							for (TInt dc=-1;dc<=1;dc++)
								if (dr||dc) AddPseudoMove(r,c,r+dr,c+dc,side,moves);
						} break;
					}
				}
		}

	TBool IsSquareAttacked(TInt r, TInt c, TInt byWho) const
		{
		RArray<TMove> moves;
		GenPseudoMoves(byWho, moves);
		for (TInt i = 0; i < moves.Count(); i++)
			if (moves[i].dr == r && moves[i].dc == c) { moves.Close(); return ETrue; }
		moves.Close();
		return EFalse;
		}

	TBool InCheck(TInt side) const
		{
		for (TInt r=0;r<8;r++) for (TInt c=0;c<8;c++)
			if (iBoard[r][c].type==EKing && iBoard[r][c].side==side)
				return IsSquareAttacked(r,c, side==EWhite?EBlack:EWhite);
		return EFalse;
		}

	TBool TryMove(TInt sr, TInt sc, TInt dr, TInt dc, TInt side)
		{
		TPiece saved = iBoard[dr][dc];
		TPiece mover = iBoard[sr][sc];
		iBoard[dr][dc] = mover;
		iBoard[sr][sc].type = 0; iBoard[sr][sc].side = 0;
		TBool inCheck = InCheck(side);
		iBoard[sr][sc] = mover;
		iBoard[dr][dc] = saved;
		return !inCheck;
		}

	void GenLegalMoves(TInt side)
		{
		RArray<TMove> pseudo;
		GenPseudoMoves(side, pseudo);
		iNLegal = 0;
		for (TInt i = 0; i < pseudo.Count() && iNLegal < 200; i++)
			{
			const TMove& m = pseudo[i];
			if (iSelected && m.sr == iSelR && m.sc == iSelC)
				{
				if (TryMove(m.sr, m.sc, m.dr, m.dc, side))
					iLegal[iNLegal++] = m;
				}
			else if (!iSelected)
				{
				if (TryMove(m.sr, m.sc, m.dr, m.dc, side))
					iLegal[iNLegal++] = m;
				}
			}
		pseudo.Close();
		}

	TBool IsLegalForSelected(TInt dr, TInt dc) const
		{
		for (TInt i = 0; i < iNLegal; i++)
			if (iLegal[i].dr == dr && iLegal[i].dc == dc) return ETrue;
		return EFalse;
		}

	void DoMove(TInt sr, TInt sc, TInt dr, TInt dc)
		{
		TPiece& dest = iBoard[dr][dc];
		if (dest.type)
			{
			TText ch = PieceChar(dest);
			if (dest.side == EWhite && iWhiteCap.Length() < iWhiteCap.MaxLength()) iWhiteCap.Append(ch);
			else if (dest.side == EBlack && iBlackCap.Length() < iBlackCap.MaxLength()) iBlackCap.Append(ch);
			}
		iBoard[dr][dc] = iBoard[sr][sc];
		iBoard[sr][sc].type = 0; iBoard[sr][sc].side = 0;
		// pawn promotion
		if (iBoard[dr][dc].type == EPawn && (dr == 0 || dr == 7))
			iBoard[dr][dc].type = EQueen;
		}

	void CheckGameOver()
		{
		TInt side = iTurn;
		RArray<TMove> pseudo;
		GenPseudoMoves(side, pseudo);
		TBool hasLegal = EFalse;
		for (TInt i = 0; i < pseudo.Count(); i++)
			{
			if (TryMove(pseudo[i].sr, pseudo[i].sc, pseudo[i].dr, pseudo[i].dc, side))
				{ hasLegal = ETrue; break; }
			}
		pseudo.Close();
		if (!hasLegal)
			{
			iGameOver = ETrue;
			if (InCheck(side))
				iMsg = (side == EWhite) ? _L("Checkmate! Black wins") : _L("Checkmate! White wins");
			else
				iMsg = _L("Stalemate - Draw");
			}
		else if (InCheck(side))
			iMsg = (side == EWhite) ? _L("White in check") : _L("Black in check");
		else
			iMsg = (side == EWhite) ? _L("White's turn") : _L("Black's turn");
		}

	TInt Evaluate() const
		{
		TInt score = 0;
		for (TInt r=0;r<8;r++) for (TInt c=0;c<8;c++)
			{
			const TPiece& p = iBoard[r][c];
			if (!p.type) continue;
			TInt v = PieceValue(p.type);
			score += (p.side == EBlack) ? v : -v;
			}
		return score;
		}

	void AiMove()
		{
		RArray<TMove> pseudo;
		GenPseudoMoves(EBlack, pseudo);
		RArray<TMove> legal;
		for (TInt i = 0; i < pseudo.Count(); i++)
			if (TryMove(pseudo[i].sr, pseudo[i].sc, pseudo[i].dr, pseudo[i].dc, EBlack))
				legal.Append(pseudo[i]);
		pseudo.Close();
		if (!legal.Count()) { legal.Close(); return; }

		TInt bestScore = -999999;
		TInt bestIdx = 0;
		for (TInt i = 0; i < legal.Count(); i++)
			{
			TPiece savedD = iBoard[legal[i].dr][legal[i].dc];
			TPiece savedS = iBoard[legal[i].sr][legal[i].sc];
			iBoard[legal[i].dr][legal[i].dc] = savedS;
			iBoard[legal[i].sr][legal[i].sc].type = 0; iBoard[legal[i].sr][legal[i].sc].side = 0;
			// pawn promo
			if (iBoard[legal[i].dr][legal[i].dc].type == EPawn && legal[i].dr == 7)
				iBoard[legal[i].dr][legal[i].dc].type = EQueen;

			TInt sc = AiMin(1, -999999, 999999);
			iBoard[legal[i].sr][legal[i].sc] = savedS;
			iBoard[legal[i].dr][legal[i].dc] = savedD;
			if (sc > bestScore) { bestScore = sc; bestIdx = i; }
			}

		DoMove(legal[bestIdx].sr, legal[bestIdx].sc, legal[bestIdx].dr, legal[bestIdx].dc);
		legal.Close();
		}

	TInt AiMax(TInt depth, TInt alpha, TInt beta)
		{
		if (depth <= 0) return Evaluate();
		RArray<TMove> pseudo;
		GenPseudoMoves(EBlack, pseudo);
		TInt best = -999999;
		for (TInt i = 0; i < pseudo.Count(); i++)
			{
			if (!TryMove(pseudo[i].sr, pseudo[i].sc, pseudo[i].dr, pseudo[i].dc, EBlack)) continue;
			TPiece savedD = iBoard[pseudo[i].dr][pseudo[i].dc];
			TPiece savedS = iBoard[pseudo[i].sr][pseudo[i].sc];
			iBoard[pseudo[i].dr][pseudo[i].dc] = savedS;
			iBoard[pseudo[i].sr][pseudo[i].sc].type = 0; iBoard[pseudo[i].sr][pseudo[i].sc].side = 0;
			TInt sc = AiMin(depth-1, alpha, beta);
			iBoard[pseudo[i].sr][pseudo[i].sc] = savedS;
			iBoard[pseudo[i].dr][pseudo[i].dc] = savedD;
			if (sc > best) best = sc;
			if (best > alpha) alpha = best;
			if (alpha >= beta) break;
			}
		pseudo.Close();
		return best;
		}

	TInt AiMin(TInt depth, TInt alpha, TInt beta)
		{
		if (depth <= 0) return Evaluate();
		RArray<TMove> pseudo;
		GenPseudoMoves(EWhite, pseudo);
		TInt best = 999999;
		for (TInt i = 0; i < pseudo.Count(); i++)
			{
			if (!TryMove(pseudo[i].sr, pseudo[i].sc, pseudo[i].dr, pseudo[i].dc, EWhite)) continue;
			TPiece savedD = iBoard[pseudo[i].dr][pseudo[i].dc];
			TPiece savedS = iBoard[pseudo[i].sr][pseudo[i].sc];
			iBoard[pseudo[i].dr][pseudo[i].dc] = savedS;
			iBoard[pseudo[i].sr][pseudo[i].sc].type = 0; iBoard[pseudo[i].sr][pseudo[i].sc].side = 0;
			TInt sc = AiMax(depth-1, alpha, beta);
			iBoard[pseudo[i].sr][pseudo[i].sc] = savedS;
			iBoard[pseudo[i].dr][pseudo[i].dc] = savedD;
			if (sc < best) best = sc;
			if (best < beta) beta = best;
			if (alpha >= beta) break;
			}
		pseudo.Close();
		return best;
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		TRect body = FpUi::Frame(gc, Rect(), *font, _L("Chess"),
				_L("New"), _L("Exit"));

		// message
		FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), iMsg, 0,
				iGameOver ? TRgb(0xE0,0x40,0x40) : FpUi::Accent());
		body.iTl.iY += lh;

		// captured
		if (iBlackCap.Length())
			{ FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), iBlackCap, -1, FpUi::Dim()); body.iTl.iY += lh; }

		// board
		const TInt avail = Min(body.Width() - 4, body.Height() - lh - 4);
		const TInt cell = avail / 8;
		const TInt bw = cell * 8;
		const TInt bx = body.iTl.iX + (body.Width() - bw) / 2;
		const TInt by = body.iTl.iY + 2;

		for (TInt r = 0; r < 8; r++)
			for (TInt c = 0; c < 8; c++)
				{
				TRect cr(bx + c * cell, by + r * cell, bx + (c + 1) * cell, by + (r + 1) * cell);
				TBool light = ((r + c) % 2 == 0);
				TRgb bg = light ? TRgb(0xB0, 0x88, 0x68) : TRgb(0x70, 0x50, 0x38);

				// highlight legal moves
				if (iSelected)
					{
					for (TInt i = 0; i < iNLegal; i++)
						if (iLegal[i].dr == r && iLegal[i].dc == c)
							{ bg = TRgb(0x40, 0x90, 0x40); break; }
					if (r == iSelR && c == iSelC)
						bg = FpUi::Selection();
					}
				// cursor
				if (r == iCurR && c == iCurC)
					bg = FpUi::Accent();

				FpUi::Fill(gc, cr, bg);

				const TPiece& p = iBoard[r][c];
				if (p.type)
					{
					TBuf<2> ch; ch.Append(PieceChar(p));
					gc.UseFont(font);
					gc.SetPenColor(p.side == EWhite ? KRgbWhite : TRgb(0x20,0x20,0x20));
					TInt tw = font->TextWidthInPixels(ch);
					gc.DrawText(ch, TPoint(cr.iTl.iX + (cell - tw)/2, cr.iTl.iY + font->AscentInPixels() + (cell - lh)/2));
					gc.DiscardFont();
					}
				}

		TInt capY = by + bw + 2;
		if (iWhiteCap.Length())
			FpUi::Text(gc, *font, TRect(TPoint(body.iTl.iX, capY), TSize(body.Width(), lh)), iWhiteCap, -1, FpUi::Dim());
		}

	TPiece iBoard[8][8];
	TInt iCurR, iCurC;
	TBool iSelected;
	TInt iSelR, iSelC;
	TInt iTurn;
	TBool iGameOver;
	TBuf<40> iMsg;
	TBuf<16> iWhiteCap;
	TBuf<16> iBlackCap;
	TMove iLegal[200];
	TInt iNLegal;
	};

class CChessAppUi : public CAknAppUi
	{
	void ConstructL() { BaseConstructL(ENoAppResourceFile|ENoScreenFurniture); iView=new(ELeave)CChessView; iView->ConstructL(ClientRect()); AddToStackL(iView); }
	~CChessAppUi() { if(iView){RemoveFromStack(iView);delete iView;} }
	CChessView* iView;
	};
class CChessDoc : public CAknDocument { public: CChessDoc(CAknApplication& a):CAknDocument(a){} CEikAppUi* CreateAppUiL(){return new(ELeave)CChessAppUi;} };
class CChessApp : public CAknApplication { TUid AppDllUid()const{return KUidChess;} CApaDocument* CreateDocumentL(){return new(ELeave)CChessDoc(*this);} };
EXPORT_C CApaApplication* NewApplication(){return new CChessApp;}
GLDEF_C TInt E32Main(){return EikStart::RunApplication(NewApplication);}
